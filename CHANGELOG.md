<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# Changelog

## 0.3.2 - 2026-12-23

- cpp23

  - Every type and alias but an `enum class` ends in `_t`, and every field
    in `_`: `decoder` is `decoder_t`, `run.position` is `run.position_`.
  - `decoder_t::feed` gives one event at a time, a `clear_t`, a run or an
    `end_of_frame_t`, not a whole frame: the decoder holds one run at most.
    An error comes after the events before it in its frame.
  - `composer_t::apply` takes an event, not a frame.
  - `encoder_t::put` checks each run when its turn comes, not the whole
    frame first: the runs before a refused one are written. After a
    refused run, the encoder refuses every call.

- python

  - `Decoder` and `Reader` give one event at a time, a `Clear`, a run or an
    `EndOfFrame`, not a whole frame: they hold one run at most. `Frame` is
    removed.
  - `Decoder.feed` gives its events as they are taken, and raises an error
    where the stream breaks, not at the next call. It never reads input
    twice.
  - `Composer.apply` and `Writer.write` take an event, and check each run
    when its turn comes. `Writer` raises `ValueError` for an event out of
    order.

- js

  - `Decoder.feed` gives one event at a time, a clear, a run or an
    `endOfFrame`, not whole frames: the decoder holds one run at most. The
    events are read as they are taken, and an error comes after the events
    before it.
  - `Composer.apply` and `Encoder.put` take an event, and check each run
    when its turn comes.
  - `dtan`: a text that starts with U+FEFF keeps it when read.

- csharp

  - `ReadEvents` replaces `ReadFrames`: it gives one event at a time, a
    `Clear`, a run or an `EndOfFrame`, and the reader holds one run at most.
    `Frame` is removed.
  - The async versions of the reader's and writer's methods are removed.
  - `Composer.Apply` and the writers take an event, and check each run when
    its turn comes.
  - The readers and writers use their `Stream` one octet at a time, without
    buffers of their own. A reader takes nothing after end-of-stream.

## cpp23/0.3.1 - 2026-12-20

- `decoder::feed` takes one octet, not a span, and returns the frame
  that ends at it; `fed` is removed.
- The examples read and write the file directly, without buffers of
  their own.

## 0.3.0 - 2026-12-18

The ports follow
[dots-stream 0.3.0](https://github.com/PawelPajor/dots-stream/releases/tag/0.3.0),
which splits the format into two flavours: DOTS, blocks only, and DTAN,
blocks and text.

- Each port comes in both flavours, in its own folder: `dots/` and
  `dtan/`. The former ports become the `dtan` ones.
- DTAN ports: fourcc `dtan`, header without `flags`, codes renumbered,
  no `UNEXPECTED_TEXT`. A text run cut short inside a UTF-8 sequence
  gives `INVALID_TEXT` (ERR-5).
- DOTS ports: new, the DTAN ports without the text layer.
- c99: the frame-based model level is removed; the event level remains.
- python and csharp, prototypes of 0.2, implement 0.3.0.
- Every port is versioned 0.3.0.
