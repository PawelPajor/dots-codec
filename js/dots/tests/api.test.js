// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

import assert from 'node:assert/strict';
import { test } from 'node:test';

import { Code, Composer, Decoder, DotsError, Encoder } from '../src/index.js';

const header = { columns: 4, rows: 2, frameRate: 10 };
const outside = { runs: [{ x: 9, y: 0, blocks: [1] }] };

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
      encoder.put({ clear: true, runs: [{ x: 1, y: 1, blocks: [0x39, 0xff] }] }),
      encoder.finish(),
    ]),
  );

  decoder.finish();
  assert.deepEqual(frames, [
    { clear: true, runs: [{ x: 1, y: 1, blocks: Uint8Array.of(0x39, 0xff) }] },
  ]);
});

test('a composer refuses a bad frame whole and keeps its state', () => {
  const composer = new Composer(header);

  composer.apply({ runs: [{ x: 0, y: 0, blocks: [7] }] });
  assert.throws(
    () =>
      composer.apply({
        clear: true,
        runs: [{ x: 0, y: 0, blocks: [1] }, ...outside.runs],
      }),
    failsWith(Code.OUTSIDE_GRID),
  );
  assert.equal(composer.block(0, 0), 7);
  composer.apply({ clear: true, runs: [{ x: 2, y: 1, blocks: [0x47] }] });
  assert.equal(composer.block(0, 0), 0);
  assert.equal(composer.block(2, 1), 0x47);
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
    () => encoder.put({ runs: [{ x: -1, y: 0, blocks: [] }] }),
    RangeError,
  );
  assert.throws(() => new Composer(header).block(4, 0), RangeError);
});
