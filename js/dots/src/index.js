// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

// A reader and writer of DOTS streams: the c99/dots port, compiled to
// WebAssembly, with as little JS around it as practical.

import wasm from './wasm.js';

const compiled = new WebAssembly.Module(
  Uint8Array.from(atob(wasm), (c) => c.charCodeAt(0)),
);

const instance = () => new WebAssembly.Instance(compiled).exports;

/**
 * Codes: those of the specification, and the port's own, negative.
 * UNSUPPORTED_BY_JS: a value above 2^53 - 1, the largest a JS number
 * holds exactly. OUT_OF_MEMORY: a grid too large for memory.
 */
export const Code = Object.freeze({
  OK: 0,
  UNSUPPORTED_VERSION: 1,
  INVALID_VALUE: 2,
  OUTSIDE_GRID: 3,
  TRUNCATED: 4,
  MALFORMED: 5,
  TOO_LARGE: 6,
  UNSUPPORTED_BY_JS: -1,
  OUT_OF_MEMORY: -2,
});

const names = Object.fromEntries(
  Object.entries(Code).map(([name, value]) => [value, name]),
);

/** A failure a stream's content causes. */
export class DotsError extends Error {
  /**
   * @param {number} code one of Code
   * @param {number} offset the octet of the stream where it fails
   */
  constructor(code, offset) {
    super(`${names[code] ?? code} at offset ${offset}`);
    this.name = 'DotsError';
    this.code = code;
    this.offset = offset;
  }
}

const nothing = new Uint8Array(0);

// Event types of the c99 reader.
const NONE = 0;
const HEADER = 1;
const FRAME = 2;
const RUN = 3;
const CHUNK = 4;
const END_OF_BLOCKS = 5;
const END_OF_STREAM = 6;
const ERROR = 7;

// Statuses of the c99 writer.
const OK = 0;
const ILL_FORMED = 1;
const OUT_OF_ORDER = 2;

// Where the shim gives an event.
const TO_WRITER = 0;
const TO_COMPOSER = 1;

const shared = instance();

/**
 * The Braille pattern of a block (Section 5 of dots/content.md).
 *
 * @param {number} block a block, 0 to 255
 * @returns {string} its character, U+2800 to U+28FF
 */
export function braille(block) {
  return String.fromCodePoint(shared.dots_js_braille(block));
}

// A value given by the caller: an integer from 0 to 2^53 - 1.
function value(number, name) {
  if (!Number.isSafeInteger(number)) {
    throw new TypeError(`${name} is not an integer from 0 to 2^53 - 1`);
  }
  if (number < 0) {
    throw new RangeError(`${name} is negative`);
  }
  return number;
}

// Gives a header to the writer of an instance: the writer's status.
function putHeader(e, {
  columns,
  rows,
  frameRate,
  version = {
    major: shared.dots_js_spec_major(),
    minor: shared.dots_js_spec_minor(),
    update: 0,
  },
}) {
  return e.dots_js_put_header(
    value(version.major, 'version.major'),
    value(version.minor, 'version.minor'),
    value(version.update, 'version.update'),
    value(columns, 'columns'),
    value(rows, 'rows'),
    value(frameRate, 'frameRate'),
  );
}

// Throws for a status of the writer other than OK.
function check(e, status, offset) {
  if (status === ILL_FORMED) {
    throw new DotsError(e.dots_js_result_code(), offset);
  }
  if (status === OUT_OF_ORDER) {
    throw new Error('a call out of order');
  }
  if (status !== OK) {
    throw new Error(`the writer refused an event: status ${status}`);
  }
}

// The data of a run, in octets.
function dataOf(run) {
  return run.blocks instanceof Uint8Array
    ? run.blocks
    : Uint8Array.from(run.blocks);
}

// Gives a run to the writer or the composer of an instance, in chunks. Each
// status goes to step.
function putRun(e, to, { x, y }, data, step) {
  const capacity = e.dots_js_input_capacity();

  step(e.dots_js_put_run(to, value(x, 'x'), value(y, 'y'), data.length));
  for (let start = 0; start < data.length; start += capacity) {
    const chunk = data.subarray(start, start + capacity);

    new Uint8Array(e.memory.buffer, e.dots_js_input() >>> 0,
      chunk.length).set(chunk);
    step(e.dots_js_put_chunk(to, chunk.length));
  }
}

const notAnEvent = (event) =>
  new TypeError(`not an event: type ${event?.type}`);

// The octets of the event the writer of an instance wrote last.
function written(e) {
  return new Uint8Array(
    e.memory.buffer,
    e.dots_js_result_octets() >>> 0,
    e.dots_js_result_size(),
  ).slice();
}

function concat(parts) {
  const all = new Uint8Array(parts.reduce((n, part) => n + part.length, 0));
  let at = 0;

  for (const part of parts) {
    all.set(part, at);
    at += part.length;
  }
  return all;
}

/**
 * A push decoder: give it the stream in pieces of any size, in order. It
 * gives the stream event by event, and holds one run at most, never a
 * frame. An event is one of
 *
 * - { type: 'clear' }, first in its frame, if the frame has one
 * - { type: 'run', x, y, blocks }, blocks being a Uint8Array
 * - { type: 'endOfFrame' }
 *
 * @example
 * const decoder = new Decoder();
 * for (const event of decoder.feed(bytes)) { ... }
 * decoder.finish();
 */
export class Decoder {
  #e = instance();
  #piece = nothing; // what the instance has not taken yet
  #run = null; // the run being read
  #left = 0; // its octets still to come
  #data = new Uint8Array(64); // its octets so far, reused for each run
  #size = 0;
  #error = null;

  /** The header, once fed: null before. */
  header = null;

  constructor() {
    this.#e.dots_js_reader_init();
  }

  /**
   * Takes the next piece of the stream, and gives its events. They are read
   * as they are taken, so the piece must not change before that. Events not
   * taken when the next piece comes are given with those of that piece.
   *
   * @param {Uint8Array} piece
   * @returns {Iterable<object>} the events
   * @throws {DotsError} where the stream fails, then at every later call
   */
  feed(piece) {
    if (this.#error) {
      throw this.#error;
    }
    this.#piece = this.#piece.length === 0 ? piece : concat([this.#piece, piece]);
    if (this.header === null) {
      this.#next(true);
    }
    return this.#events();
  }

  /**
   * Ends the input. Events not taken are dropped.
   *
   * @throws {DotsError} TRUNCATED if the stream has not ended
   */
  finish() {
    while (this.#next() !== null);
    if (this.#e.dots_js_finish() === ERROR) {
      this.#fail();
    }
  }

  *#events() {
    for (let event = this.#next(); event !== null; event = this.#next()) {
      yield event;
    }
  }

  // The next event, or null if the piece ends before it, or, if asked,
  // once the header is read.
  #next(untilHeader = false) {
    const e = this.#e;

    if (this.#error) {
      throw this.#error;
    }
    for (;;) {
      switch (e.dots_js_next()) {
        case NONE:
          if (this.#piece.length === 0) {
            return null;
          }
          this.#supply();
          break;
        case HEADER:
          this.header = this.#readHeader();
          if (untilHeader) {
            return null;
          }
          break;
        case FRAME:
          if (e.dots_js_clear()) {
            return { type: 'clear' };
          }
          break;
        case RUN:
          this.#run = {
            type: 'run',
            x: e.dots_js_run_x(),
            y: e.dots_js_run_y(),
          };
          this.#left = e.dots_js_run_count();
          this.#size = 0;
          if (this.#left === 0) {
            return this.#endRun();
          }
          break;
        case CHUNK:
          this.#take(new Uint8Array(e.memory.buffer, e.dots_js_chunk() >>> 0,
            e.dots_js_chunk_size()));
          if (this.#left === 0) {
            return this.#endRun();
          }
          break;
        case END_OF_BLOCKS:
          return { type: 'endOfFrame' };
        case END_OF_STREAM:
          this.#piece = nothing; // STR-2
          break;
        case ERROR:
          this.#fail();
      }
    }
  }

  // Gives the instance as much of the piece as it takes.
  #supply() {
    const e = this.#e;
    const part = this.#piece.subarray(0, e.dots_js_input_capacity());

    new Uint8Array(e.memory.buffer, e.dots_js_input() >>> 0,
      part.length).set(part);
    e.dots_js_supply(part.length);
    this.#piece = this.#piece.subarray(part.length);
  }

  #readHeader() {
    const e = this.#e;

    return {
      version: {
        major: e.dots_js_major(),
        minor: e.dots_js_minor(),
        update: e.dots_js_update(),
      },
      columns: e.dots_js_columns(),
      rows: e.dots_js_rows(),
      frameRate: e.dots_js_frame_rate(),
    };
  }

  // Adds a chunk to the run.
  #take(chunk) {
    const size = this.#size + chunk.length;

    if (size > this.#data.length) {
      const larger = new Uint8Array(Math.max(size, 2 * this.#data.length));

      larger.set(this.#data.subarray(0, this.#size));
      this.#data = larger;
    }
    this.#data.set(chunk, this.#size);
    this.#size = size;
    this.#left -= chunk.length;
  }

  #endRun() {
    const run = this.#run;

    this.#run = null;
    run.blocks = this.#data.slice(0, this.#size);
    return run;
  }

  #fail() {
    this.#error = new DotsError(this.#e.dots_js_code(),
      this.#e.dots_js_offset());
    throw this.#error;
  }
}

/**
 * An encoder: start, put for each event, finish. Each gives its octets. A
 * run that breaks a stream requirement is refused, and the encoder can go
 * on.
 *
 * @example
 * const encoder = new Encoder();
 * out.write(encoder.start({ columns: 16, rows: 4, frameRate: 10 }));
 * out.write(encoder.put({ type: 'clear' }));
 * out.write(encoder.put({ type: 'endOfFrame' }));
 * out.write(encoder.finish());
 */
export class Encoder {
  #e = instance();
  #written = 0;
  #inFrame = false;

  constructor() {
    this.#e.dots_js_writer_init();
  }

  /**
   * Starts the stream.
   *
   * @param {object} header columns, rows, frameRate and version
   *        (default the specification's)
   * @returns {Uint8Array} the octets of the header
   * @throws {DotsError} if the header breaks a stream requirement
   */
  start(header) {
    const e = this.#e;

    check(e, putHeader(e, header), this.#written);
    return this.#emit([written(e)]);
  }

  /**
   * Encodes an event, as Decoder gives it. In a frame come a clear, if
   * any, its runs, then an endOfFrame.
   *
   * @returns {Uint8Array} its octets
   * @throws {DotsError} if a run breaks a stream requirement
   */
  put(event) {
    const e = this.#e;
    const parts = [];
    const step = (status) => {
      check(e, status, this.#written);
      parts.push(written(e));
    };

    e.dots_js_save();
    try {
      this.#put(event, step);
    } catch (error) {
      e.dots_js_restore();
      throw error;
    }
    this.#inFrame = event.type !== 'endOfFrame';
    return this.#emit(parts);
  }

  /**
   * Ends the stream.
   *
   * @returns {Uint8Array} the octets of end-of-stream
   */
  finish() {
    const e = this.#e;

    check(e, e.dots_js_put_end(TO_WRITER, END_OF_STREAM), this.#written);
    return this.#emit([written(e)]);
  }

  #put(event, step) {
    const e = this.#e;

    if (event.type === 'clear') {
      step(e.dots_js_put_frame(TO_WRITER, 1));
      return;
    }
    if (!this.#inFrame) {
      step(e.dots_js_put_frame(TO_WRITER, 0));
    }
    switch (event.type) {
      case 'run':
        putRun(e, TO_WRITER, event, dataOf(event), step);
        break;
      case 'endOfFrame':
        step(e.dots_js_put_end(TO_WRITER, END_OF_BLOCKS));
        break;
      default:
        throw notAnEvent(event);
    }
  }

  #emit(parts) {
    const octets = parts.length === 1 ? parts[0] : concat(parts);

    this.#written += octets.length;
    return octets;
  }
}

/**
 * The state of the grid: events applied, in stream order, to the initial
 * state. At an endOfFrame, the state is the one the frame leaves. A run
 * that breaks a stream requirement is refused, and the state stays as it
 * was.
 */
export class Composer {
  #e = instance();

  /**
   * @param {object} header the header of the stream, as Decoder gives it
   * @throws {DotsError} if the header breaks a stream requirement, or
   *         OUT_OF_MEMORY if the grid does not fit in memory
   */
  constructor(header) {
    const e = this.#e;

    e.dots_js_writer_init();
    check(e, putHeader(e, header), 0);

    const code = e.dots_js_composer_init();

    if (code !== 0) {
      throw new DotsError(code, 0);
    }
    // The writer checks each run, from this state: the start of a frame.
    check(e, e.dots_js_put_frame(TO_WRITER, 0), 0);
    e.dots_js_save();
    this.columns = header.columns;
    this.rows = header.rows;
  }

  /**
   * Applies an event.
   *
   * @param {object} event an event, as Decoder gives it
   * @throws {DotsError} if a run breaks a stream requirement
   */
  apply(event) {
    switch (event.type) {
      case 'clear':
        this.#e.dots_js_put_frame(TO_COMPOSER, 1);
        break;
      case 'run':
        this.#applyRun(event);
        break;
      case 'endOfFrame':
        break;
      default:
        throw notAnEvent(event);
    }
  }

  #applyRun(run) {
    const e = this.#e;
    const data = dataOf(run);
    const step = (status) => check(e, status, 0);

    e.dots_js_restore();
    putRun(e, TO_WRITER, run, data, step);
    putRun(e, TO_COMPOSER, run, data, step);
  }

  /**
   * The block of a cell of the grid.
   *
   * @returns {number} the block, 0 to 255
   */
  block(x, y) {
    if (!(x >= 0 && x < this.columns && y >= 0 && y < this.rows)) {
      throw new RangeError(`(${x}, ${y}) is outside the grid`);
    }

    return this.#e.dots_js_block(y * this.columns + x);
  }
}
