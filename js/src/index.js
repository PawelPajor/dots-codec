// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

// A reader and writer of DOTS streams: the c99 port, compiled to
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
  UNEXPECTED_TEXT: 3,
  OUTSIDE_GRID: 4,
  TRUNCATED: 5,
  MALFORMED: 6,
  TOO_LARGE: 7,
  INVALID_TEXT: 8,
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

// Event types of the c99 reader.
const NONE = 0;
const HEADER = 1;
const FRAME = 2;
const RUN = 3;
const CHUNK = 4;
const END_OF_BLOCKS = 5;
const END_OF_TEXT = 6;
const END_OF_STREAM = 7;
const ERROR = 8;

// Statuses of the c99 writer.
const OK = 0;
const ILL_FORMED = 1;
const OUT_OF_ORDER = 2;

// Where the shim gives an event.
const TO_WRITER = 0;
const TO_COMPOSER = 1;

const shared = instance();

/**
 * The Braille pattern of a block (Section 5 of dots-content.md).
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
  containsText = false,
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
    containsText ? 1 : 0,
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
    throw new Error('a call out of order: start, put for each frame, finish');
  }
  if (status !== OK) {
    throw new Error(`the writer refused an event: status ${status}`);
  }
}

// Gives a frame, event by event, to the writer or the composer of an
// instance. Each status goes to step, with the octets of the event.
function putFrame(e, to, { clear = false, blocks = [], texts = [] }, step) {
  step(e.dots_js_put_frame(to, clear ? 1 : 0));
  for (const run of blocks) {
    putRun(e, to, false, run, Uint8Array.from(run.blocks), step);
  }
  step(e.dots_js_put_end(to, END_OF_BLOCKS));
  for (const run of texts) {
    if (!run.text.isWellFormed()) {
      throw new TypeError('a text has a lone surrogate');
    }
    putRun(e, to, true, run, new TextEncoder().encode(run.text), step);
  }
  step(e.dots_js_put_end(to, END_OF_TEXT));
}

function putRun(e, to, text, { x, y }, data, step) {
  const capacity = e.dots_js_input_capacity();

  step(e.dots_js_put_run(to, text ? 1 : 0, value(x, 'x'), value(y, 'y'),
    data.length));
  for (let start = 0; start < data.length;) {
    let end = Math.min(start + capacity, data.length);

    // A chunk of text ends between UTF-8 sequences.
    while (text && end < data.length && (data[end] & 0xc0) === 0x80) {
      --end;
    }
    new Uint8Array(e.memory.buffer, e.dots_js_input() >>> 0, end - start).set(
      data.subarray(start, end),
    );
    step(e.dots_js_put_chunk(to, end - start));
    start = end;
  }
}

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
 * A push decoder: give it the stream in pieces of any size, in order.
 * A frame is { clear, blocks: [{ x, y, blocks }], texts: [{ x, y, text }] }.
 *
 * @example
 * const decoder = new Decoder();
 * for (const frame of decoder.feed(bytes)) { ... }
 * decoder.finish();
 */
export class Decoder {
  #e = instance();
  #frame = null;
  #run = null;

  /** The header, once read: null before. */
  header = null;

  constructor() {
    this.#e.dots_js_reader_init();
  }

  /**
   * Reads the next piece of the stream.
   *
   * @param {Uint8Array} data
   * @returns {object[]} the frames it completes
   * @throws {DotsError} if the stream fails, then at every later call
   */
  feed(data) {
    const e = this.#e;
    const capacity = e.dots_js_input_capacity();
    const frames = [];

    for (let start = 0; start === 0 || start < data.length;
      start += capacity) {
      const piece = data.subarray(start, start + capacity);

      new Uint8Array(e.memory.buffer, e.dots_js_input() >>> 0,
        piece.length).set(piece);
      e.dots_js_supply(piece.length);
      for (let type = e.dots_js_next(); type !== NONE;
        type = e.dots_js_next()) {
        this.#handle(type, frames);
      }
    }
    return frames;
  }

  /**
   * Ends the input.
   *
   * @throws {DotsError} TRUNCATED if the stream has not ended
   */
  finish() {
    if (this.#e.dots_js_finish() === ERROR) {
      this.#fail();
    }
  }

  #fail() {
    throw new DotsError(this.#e.dots_js_code(), this.#e.dots_js_offset());
  }

  #handle(type, frames) {
    const e = this.#e;

    switch (type) {
      case HEADER:
        this.header = {
          version: {
            major: e.dots_js_major(),
            minor: e.dots_js_minor(),
            update: e.dots_js_update(),
          },
          containsText: e.dots_js_contains_text() !== 0,
          columns: e.dots_js_columns(),
          rows: e.dots_js_rows(),
          frameRate: e.dots_js_frame_rate(),
        };
        break;
      case FRAME:
        this.#frame = { clear: e.dots_js_clear() !== 0, blocks: [], texts: [] };
        break;
      case RUN:
        this.#run = { x: e.dots_js_run_x(), y: e.dots_js_run_y(), parts: [] };
        (e.dots_js_run_text() ? this.#frame.texts : this.#frame.blocks).push(
          this.#run,
        );
        break;
      case CHUNK:
        this.#run.parts.push(
          new Uint8Array(e.memory.buffer, e.dots_js_chunk() >>> 0,
            e.dots_js_chunk_size()).slice(),
        );
        break;
      case END_OF_TEXT:
        frames.push(this.#done());
        break;
      case ERROR:
        this.#fail();
    }
  }

  // The frame read, its runs joined.
  #done() {
    const { clear, blocks, texts } = this.#frame;
    const decoder = new TextDecoder();

    this.#frame = null;
    this.#run = null;
    return {
      clear,
      blocks: blocks.map(({ x, y, parts }) => ({ x, y, blocks: concat(parts) })),
      texts: texts.map(({ x, y, parts }) => ({
        x,
        y,
        text: decoder.decode(concat(parts)),
      })),
    };
  }
}

/**
 * An encoder, in three steps: start, put for each frame, finish. Each
 * gives its octets. A frame that breaks a stream requirement is refused
 * whole, and the encoder stays usable.
 *
 * @example
 * const encoder = new Encoder();
 * out.write(encoder.start({ columns: 16, rows: 4, frameRate: 10 }));
 * out.write(encoder.put({ clear: true, blocks: [], texts: [] }));
 * out.write(encoder.finish());
 */
export class Encoder {
  #e = instance();
  #written = 0;

  constructor() {
    this.#e.dots_js_writer_init();
  }

  /**
   * Starts the stream.
   *
   * @param {object} header columns, rows, frameRate, containsText
   *        (default false) and version (default the specification's)
   * @returns {Uint8Array} the octets of the header
   * @throws {DotsError} if the header breaks a stream requirement
   */
  start(header) {
    const e = this.#e;

    check(e, putHeader(e, header), this.#written);
    return this.#emit([written(e)]);
  }

  /**
   * Encodes a frame, as Decoder gives it.
   *
   * @returns {Uint8Array} its octets
   * @throws {DotsError} if the frame breaks a stream requirement
   */
  put(frame) {
    const e = this.#e;
    const parts = [];
    let offset = this.#written;

    e.dots_js_save();
    try {
      putFrame(e, TO_WRITER, frame, (status) => {
        check(e, status, offset);
        parts.push(written(e));
        offset += parts.at(-1).length;
      });
    } catch (error) {
      e.dots_js_restore();
      throw error;
    }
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

  #emit(parts) {
    const octets = concat(parts);

    this.#written += octets.length;
    return octets;
  }
}

/**
 * The state of the grid: frames applied, in stream order, to the
 * initial state. A frame that breaks a stream requirement is refused
 * whole, and the state stays as it was.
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
    this.columns = header.columns;
    this.rows = header.rows;
  }

  /**
   * Applies a frame.
   *
   * @param {object} frame a frame, as Decoder gives it
   * @throws {DotsError} if the frame breaks a stream requirement
   */
  apply(frame) {
    const e = this.#e;

    e.dots_js_save();
    try {
      putFrame(e, TO_WRITER, frame, (status) => check(e, status, 0));
    } catch (error) {
      e.dots_js_restore();
      throw error;
    }
    putFrame(e, TO_COMPOSER, frame, () => {});
  }

  /**
   * A cell of the grid.
   *
   * @returns {{character: string | null, block: number}}
   */
  cell(x, y) {
    if (!(x >= 0 && x < this.columns && y >= 0 && y < this.rows)) {
      throw new RangeError(`(${x}, ${y}) is outside the grid`);
    }

    const index = y * this.columns + x;
    const character = this.#e.dots_js_cell_character(index);

    return {
      character: character === 0 ? null : String.fromCodePoint(character),
      block: this.#e.dots_js_cell_block(index),
    };
  }
}
