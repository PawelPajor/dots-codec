// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

// Every case of the validation suite and every example of the spec.
// Each stream is read whole and octet by octet. A reject case gives the
// code and offset of its .meta. Any other stream is accepted, with the
// header of its .meta if it has one, composed into the frames of its
// .surface if it has one, and encoded again: octet for octet the same
// stream, up to its end-of-stream (STR-2).
//
// leb128-max has a frame rate of 2^64 - 1, above the largest value this
// port handles: it fails with UNSUPPORTED_BY_JS, by design. limits.test.js
// is its JS version.

import assert from 'node:assert/strict';
import { existsSync, readdirSync, readFileSync } from 'node:fs';
import { join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';

import { parse } from 'smol-toml';

import {
  Code,
  Composer,
  Decoder,
  DtanError,
  Encoder,
  braille,
} from '../src/index.js';

const spec = fileURLToPath(new URL('../../../spec/', import.meta.url));
const suite = join(spec, 'dtan', 'validation-suite');
const unsupported = join(suite, 'accept', 'leb128-max.dtan');

const streams = [
  join(suite, 'accept'),
  join(suite, 'reject'),
  join(spec, 'dtan', 'examples'),
].flatMap((dir) =>
  readdirSync(dir)
    .filter((name) => name.endsWith('.dtan'))
    .map((name) => join(dir, name)),
);

function read(data, piece) {
  const decoder = new Decoder();
  const events = [];

  for (let i = 0; i < data.length; i += piece) {
    events.push(...decoder.feed(data.subarray(i, i + piece)));
  }
  decoder.finish();
  return { header: decoder.header, events };
}

function write(header, events) {
  const encoder = new Encoder();

  return Buffer.concat([
    encoder.start(header),
    ...events.map((event) => encoder.put(event)),
    encoder.finish(),
  ]);
}

// The surface of each frame, as a .surface file has it.
function surfaces(header, events) {
  const composer = new Composer(header);
  let text = '';

  for (const event of events) {
    composer.apply(event);
    if (event.type !== 'endOfFrame') {
      continue;
    }
    for (let y = 0; y < header.rows; ++y) {
      for (let x = 0; x < header.columns; ++x) {
        const { character, block } = composer.cell(x, y);

        text += character ?? braille(block);
      }
    }
  }
  return text;
}

// U+2800 and U+0020 both stand for an empty cell.
const empty = (text) => text.replaceAll(' ', '⠀');

function fails(data, piece, code, offset) {
  assert.throws(
    () => read(data, piece),
    (error) =>
      error instanceof DtanError &&
      error.code === code &&
      (offset === undefined || error.offset === offset),
  );
}

for (const path of streams) {
  const base = path.slice(0, -'.dtan'.length);
  const data = new Uint8Array(readFileSync(path));
  const meta = existsSync(`${base}.meta`)
    ? parse(readFileSync(`${base}.meta`, 'utf8'))
    : {};

  for (const piece of [data.length || 1, 1]) {
    test(`${base.slice(spec.length)} in pieces of ${piece}`, () => {
      if (path === unsupported) {
        fails(data, piece, Code.UNSUPPORTED_BY_JS);
        return;
      }
      if (meta.code !== undefined) {
        fails(data, piece, Code[meta.code], meta.offset);
        return;
      }

      const { header, events } = read(data, piece);
      const written = write(header, events);

      assert.deepEqual(written, Buffer.from(data.subarray(0, written.length)));
      if (meta.header) {
        const expected = meta.header;
        const { major, minor, update } = header.version;

        assert.equal(`${major}.${minor}.${update}`, expected['dtan-version']);
        assert.equal(header.columns, expected.columns);
        assert.equal(header.rows, expected.rows);
        assert.equal(header.frameRate, Number(expected['frame-rate']));
      }
      if (existsSync(`${base}.surface`)) {
        assert.equal(
          empty(surfaces(header, events)),
          empty(readFileSync(`${base}.surface`, 'utf8')),
        );
      }
    });
  }
}
