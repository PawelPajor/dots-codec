<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# Javascript

A reader and writer of DTAN streams: the [c99/dtan](../c99/dtan/) port,
compiled to WebAssembly and embedded in `src/wasm.js`. It does no I/O: it takes
and gives octets.

```js
import { Composer, Decoder, Encoder } from 'dots-codec';

const decoder = new Decoder();
const frames = decoder.feed(bytes);   // in pieces of any size
decoder.finish();

const composer = new Composer(decoder.header);
for (const frame of frames) {
  composer.apply(frame);
  composer.cell(0, 0);                // { character, block }
}

const encoder = new Encoder();
out.write(encoder.start({ columns: 16, rows: 4, frameRate: 10 }));
out.write(encoder.put({ clear: true, blocks: [{ x: 0, y: 0, blocks: [0x35] }] }));
out.write(encoder.finish());
```

A frame is `{ clear, blocks: [{ x, y, blocks }], texts: [{ x, y, text }] }`.

## Errors

A failure a stream causes is a `DotsError`, with its `code` and
`offset`. Besides the codes of the specification, the port has its own:

- `UNSUPPORTED_BY_JS` (-1): a value above 2^53 - 1. Every value is a
  JS `number`, which holds integers exactly only up to there.
- `OUT_OF_MEMORY` (-2): a grid too large for memory.

A misuse, such as a call out of the order `start`, `put`, `finish`,
throws a standard JS error.

## Build and test

`build.sh` needs a clang with the `wasm32` target and `wasm-ld`. The
tests need Node 22 or later:

```sh
CLANG=/opt/homebrew/opt/llvm/bin/clang ./build.sh
npm ci
node --test
```
