// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

import assert from 'node:assert/strict';
import { test } from 'node:test';

import { Code, Composer, Decoder, DotsError, Encoder } from '../src/index.js';

const header = { columns: 4, rows: 2, frameRate: 10, containsText: true };
const outside = { blocks: [{ x: 9, y: 0, blocks: [1] }] };

const failsWith = (code) => (error) =>
  error instanceof DotsError && error.code === code;

test('an encoder refuses a bad frame whole and stays usable', () => {
  const encoder = new Encoder();
  const start = encoder.start(header);

  assert.throws(() => encoder.put(outside), failsWith(Code.OUTSIDE_GRID));

  const decoder = new Decoder();
  const frames = decoder.feed(
    Buffer.concat([
      start,
      encoder.put({ clear: true, texts: [{ x: 1, y: 1, text: 'a€' }] }),
      encoder.finish(),
    ]),
  );

  decoder.finish();
  assert.deepEqual(frames, [
    { clear: true, blocks: [], texts: [{ x: 1, y: 1, text: 'a€' }] },
  ]);
});

test('a composer refuses a bad frame whole and keeps its state', () => {
  const composer = new Composer(header);

  composer.apply({ blocks: [{ x: 0, y: 0, blocks: [7] }] });
  assert.throws(
    () =>
      composer.apply({
        clear: true,
        blocks: [{ x: 0, y: 0, blocks: [1] }, ...outside.blocks],
      }),
    failsWith(Code.OUTSIDE_GRID),
  );
  assert.deepEqual(composer.cell(0, 0), { character: null, block: 7 });
  composer.apply({ texts: [{ x: 2, y: 1, text: '€' }] });
  assert.deepEqual(composer.cell(2, 1), { character: '€', block: 0 });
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

test('a decoder fails at every call after an error', () => {
  const decoder = new Decoder();
  const bad = new Uint8Array([0x64, 0x6f, 0x74, 0x00]);

  assert.throws(() => decoder.feed(bad), failsWith(Code.MALFORMED));
  assert.throws(() => decoder.feed(new Uint8Array()), failsWith(Code.MALFORMED));
  assert.throws(() => decoder.finish(), failsWith(Code.MALFORMED));
});

test('calls out of order throw a standard error', () => {
  const encoder = new Encoder();

  assert.throws(() => encoder.put({}), (error) => !(error instanceof DotsError));
  assert.throws(() => encoder.finish(), Error);
  encoder.start(header);
  assert.throws(() => encoder.start(header), Error);
  encoder.finish();
  assert.throws(() => encoder.put({}), Error);
});

test('misuse throws the standard errors', () => {
  const encoder = new Encoder();

  assert.throws(() => encoder.start({ ...header, rows: -1 }), RangeError);
  assert.throws(() => encoder.start({ ...header, rows: 1.5 }), TypeError);
  assert.throws(() => encoder.start({ ...header, rows: 2 ** 53 }), TypeError);
  encoder.start(header);
  assert.throws(
    () => encoder.put({ texts: [{ x: 0, y: 0, text: '\uD800' }] }),
    TypeError,
  );
  assert.throws(() => new Composer(header).cell(4, 0), RangeError);
});
