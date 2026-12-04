// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

// The JS version of leb128-max: this port handles values up to 2^53 - 1,
// the largest a JS number holds exactly, and fails above with
// UNSUPPORTED_BY_JS.

import assert from 'node:assert/strict';
import { test } from 'node:test';

import { Code, Decoder, DotsError } from '../src/index.js';

function leb128(value) {
  const octets = [];
  let rest = BigInt(value);

  while (rest >= 0x80n) {
    octets.push(Number(rest & 0x7fn) | 0x80);
    rest >>= 7n;
  }
  octets.push(Number(rest));
  return octets;
}

// A stream of 16 x 4 cells, no text, no frames, with this frame rate.
function stream(frameRate) {
  return new Uint8Array([
    0x64, 0x6f, 0x74, 0x73, // fourcc "dots"
    0x00, 0x02, 0x00, // dots-version 0.2.0
    0x00, // flags
    0x10, 0x04, // dimensions
    ...leb128(frameRate),
    0xff, // end-of-stream
  ]);
}

function read(data) {
  const decoder = new Decoder();

  decoder.feed(data);
  decoder.finish();
  return decoder.header;
}

test('a frame rate of 2^53 - 1 is read exactly', () => {
  assert.equal(read(stream(2n ** 53n - 1n)).frameRate, 2 ** 53 - 1);
});

test('a frame rate of 2^53 fails with UNSUPPORTED_BY_JS', () => {
  assert.throws(
    () => read(stream(2n ** 53n)),
    (error) =>
      error instanceof DotsError &&
      error.code === Code.UNSUPPORTED_BY_JS &&
      error.offset === 0,
  );
});
