// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

import assert from 'node:assert/strict';
import { test } from 'node:test';

import { Code, Composer, Decoder, DtanError, Encoder } from '../src/index.js';

const header = { columns: 4, rows: 2, frameRate: 10 };
const clear = { type: 'clear' };
const end = { type: 'endOfFrame' };
const run = { type: 'blockRun', x: 1, y: 1, blocks: Uint8Array.of(0x39, 0xff) };
const text = { type: 'textRun', x: 1, y: 1, text: 'a€' };
const outside = { type: 'blockRun', x: 3, y: 0, blocks: [1, 2] };

const failsWith = (code, offset) => (error) =>
  error instanceof DtanError &&
  error.code === code &&
  (offset === undefined || error.offset === offset);

function encode(events) {
  const encoder = new Encoder();

  return new Uint8Array(Buffer.concat([
    encoder.start(header),
    ...events.map((event) => encoder.put(event)),
    encoder.finish(),
  ]));
}

function decode(data) {
  const decoder = new Decoder();
  const events = [...decoder.feed(data)];

  decoder.finish();
  return events;
}

test('events are read as they were written', () => {
  // The last frame has no clear and no runs.
  const events = [run, end, clear, run, text, text, end, end];

  assert.deepEqual(decode(encode(events)), events);
});

test('an encoder refuses a bad run and goes on', () => {
  const encoder = new Encoder();
  const parts = [encoder.start(header), encoder.put(run)];
  const written = Buffer.concat(parts).length;

  assert.throws(() => encoder.put(outside),
    failsWith(Code.OUTSIDE_GRID, written));
  assert.throws(() => encoder.put({ ...text, text: 'a€bc' }),
    failsWith(Code.OUTSIDE_GRID, written));
  parts.push(encoder.put(run), encoder.put(end), encoder.finish());
  assert.deepEqual(decode(new Uint8Array(Buffer.concat(parts))),
    [run, run, end]);
});

test('a composer applies events', () => {
  const composer = new Composer(header);

  composer.apply(text); // the composer sets no order
  composer.apply(run);
  composer.apply(end);
  assert.deepEqual(composer.cell(1, 1), { character: 'a', block: 0x39 });
  assert.deepEqual(composer.cell(2, 1), { character: '€', block: 0xff });
  composer.apply({ ...text, text: '\0' });
  assert.deepEqual(composer.cell(1, 1), { character: null, block: 0x39 });
  composer.apply(clear);
  assert.deepEqual(composer.cell(2, 1), { character: null, block: 0 });
});

test('a composer refuses a bad run and keeps its state', () => {
  const composer = new Composer(header);

  composer.apply({ ...outside, blocks: [7] });
  assert.throws(() => composer.apply(outside), failsWith(Code.OUTSIDE_GRID, 0));
  assert.throws(() => composer.apply({ ...text, x: 3 }),
    failsWith(Code.OUTSIDE_GRID, 0));
  assert.deepEqual(composer.cell(3, 0), { character: null, block: 7 });
  assert.deepEqual(composer.cell(3, 1), { character: null, block: 0 });
  composer.apply(run);
});

test('a header that breaks a requirement is refused', () => {
  const zero = { ...header, columns: 0 };

  assert.throws(() => new Encoder().start(zero), failsWith(Code.INVALID_VALUE));
  assert.throws(() => new Composer(zero), failsWith(Code.INVALID_VALUE));
});

test('a grid too large for memory fails with OUT_OF_MEMORY', () => {
  assert.throws(
    () => new Composer({ ...header, columns: 2 ** 20, rows: 2 ** 20 }),
    failsWith(Code.OUT_OF_MEMORY),
  );
});

test('a decoder gives a run at its last octet', () => {
  const data = encode([clear, run, run, end]);
  const decoder = new Decoder();
  const at = [];

  data.forEach((octet, i) => {
    for (const { type } of decoder.feed(Uint8Array.of(octet))) {
      at.push([i + 1, type]);
    }
  });
  decoder.finish();
  // After a header of 10 octets.
  assert.deepEqual(at, [
    [11, 'clear'],
    [17, 'blockRun'],
    [23, 'blockRun'],
    [25, 'endOfFrame'],
  ]);
});

test('a decoder has the header once it is fed', () => {
  const decoder = new Decoder();

  decoder.feed(encode([run, end]));
  assert.equal(decoder.header.columns, 4);
});

test('a decoder keeps the events not taken', () => {
  const data = encode([run, end, end]);
  const decoder = new Decoder();

  for (const event of decoder.feed(data.subarray(0, -2))) {
    assert.deepEqual(event, run);
    break;
  }
  assert.deepEqual([...decoder.feed(data.subarray(-2))], [end, end]);
  decoder.finish();
});

test('a decoder gives the events before an error', () => {
  const data = encode([run, end]);
  const decoder = new Decoder();

  data[data.length - 1] = 0; // instead of end-of-stream

  const events = decoder.feed(data)[Symbol.iterator]();
  const fails = failsWith(Code.MALFORMED, data.length - 1);

  assert.deepEqual(events.next().value, run);
  assert.deepEqual(events.next().value, end);
  assert.throws(() => events.next(), fails);
  assert.throws(() => decoder.feed(new Uint8Array()), fails);
  assert.throws(() => decoder.finish(), fails);
});

test('a decoder ignores the octets after end-of-stream', () => {
  const decoder = new Decoder();
  const data = Buffer.concat([encode([end]), Uint8Array.of(0, 1, 2)]);

  assert.deepEqual([...decoder.feed(data)], [end]);
  assert.deepEqual([...decoder.feed(Uint8Array.of(3))], []);
  decoder.finish();
});

test('a decoder fails at every call after an error in the header', () => {
  const decoder = new Decoder();
  const bad = new Uint8Array([0x64, 0x6f, 0x74, 0x00]);

  assert.throws(() => decoder.feed(bad), failsWith(Code.MALFORMED));
  assert.throws(() => decoder.feed(new Uint8Array()), failsWith(Code.MALFORMED));
  assert.throws(() => decoder.finish(), failsWith(Code.MALFORMED));
});

test('runs longer than a chunk are read, written and composed', () => {
  const columns = 200_000;
  const wide = { columns, rows: 1, frameRate: 0 };
  const events = [
    { type: 'blockRun', x: 0, y: 0, blocks: new Uint8Array(columns).fill(5) },
    { type: 'textRun', x: 0, y: 0, text: '€'.repeat(columns) },
    end,
  ];
  const encoder = new Encoder();
  const composer = new Composer(wide);
  const data = Buffer.concat([
    encoder.start(wide),
    ...events.map((event) => encoder.put(event)),
    encoder.finish(),
  ]);

  assert.deepEqual(decode(data), events);
  events.forEach((event) => composer.apply(event));
  assert.deepEqual(composer.cell(columns - 1, 0), { character: '€', block: 5 });
});

test('a text that starts with U+FEFF keeps it', () => {
  const events = [{ ...text, text: '\uFEFFa' }, end];

  assert.deepEqual(decode(encode(events)), events);
});

test('calls out of order throw a standard error', () => {
  const encoder = new Encoder();
  const standard = (error) => error.constructor === Error;

  assert.throws(() => encoder.put(end), standard);
  assert.throws(() => encoder.finish(), standard);
  encoder.start(header);
  assert.throws(() => encoder.start(header), standard);
  encoder.put(clear);
  assert.throws(() => encoder.put(clear), standard);
  assert.throws(() => encoder.finish(), standard);
  encoder.put(text);
  assert.throws(() => encoder.put(run), standard);
  encoder.put(end);
  encoder.finish();
  assert.throws(() => encoder.put(end), standard);
});

test('misuse throws the standard errors', () => {
  const encoder = new Encoder();

  assert.throws(() => encoder.start({ ...header, rows: -1 }), RangeError);
  assert.throws(() => encoder.start({ ...header, rows: 1.5 }), TypeError);
  assert.throws(() => encoder.start({ ...header, rows: 2 ** 53 }), TypeError);
  encoder.start(header);
  assert.throws(() => encoder.put({ ...run, x: -1 }), RangeError);
  assert.throws(() => encoder.put({ ...text, text: '\uD800' }), TypeError);
  assert.throws(() => encoder.put({ type: 'frame' }), TypeError);
  assert.throws(() => new Composer(header).apply({}), TypeError);
  assert.throws(() => new Composer(header).cell(4, 0), RangeError);
});
