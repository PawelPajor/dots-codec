/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file events.h
 * The events of a stream: what the reader gives and the writer takes.
 */

#ifndef DOTS_EVENTS_H
#define DOTS_EVENTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "code.h"

/**
 * @defgroup events Events
 *
 * The parts of a stream, in stream order: what the reader gives and
 * the writer takes.
 *
 * @{
 */

/** The type of an event. */
enum dots_evt_event_type {
  /** no event */
  DOTS_EVT_EVENT_NONE,
  /** the header: event.header */
  DOTS_EVT_EVENT_HEADER,
  /** the start of a frame: event.clear */
  DOTS_EVT_EVENT_FRAME,
  /** the start of a run: event.run */
  DOTS_EVT_EVENT_RUN,
  /** octets of the current run: event.chunk */
  DOTS_EVT_EVENT_CHUNK,
  /** the end of the block layer */
  DOTS_EVT_EVENT_END_OF_BLOCKS,
  /** the end of the text layer and the frame */
  DOTS_EVT_EVENT_END_OF_TEXT,
  /** the end of the stream */
  DOTS_EVT_EVENT_END_OF_STREAM,
  /** an error: event.code */
  DOTS_EVT_EVENT_ERROR
};

/** A version (Section 4.3). */
struct dots_version {
  uint64_t major;
  uint64_t minor;
  uint64_t update;
};

/** 2D coordinates (Section 4.4). */
struct dots_coordinates {
  uint64_t x;
  uint64_t y;
};

/** The header of a stream (Section 5). */
struct dots_header {
  /**
   * dots-version. Not named dots_version: in C++, a member named after
   * its type changes the meaning of that name in the struct.
   */
  struct dots_version version;
  uint64_t flags;
  struct dots_coordinates dimensions; /**< columns, rows */
  uint64_t frame_rate;
};

/** The start of a run. */
struct dots_evt_run {
  bool text; /**< in the text layer, else in the block layer */
  uint64_t x;
  uint64_t y;
  uint64_t count;
};

/** A piece of the data of the current run. */
struct dots_evt_chunk {
  const unsigned char *octets;
  size_t size;
};

/** An event. Its type says which members hold it. */
struct dots_evt_event {
  enum dots_evt_event_type type;
  uint64_t offset; /**< the offset of the event, or of the error */
  enum dots_code code;
  bool clear; /**< the frame starts with a clear */
  struct dots_header header;
  struct dots_evt_run run;
  struct dots_evt_chunk chunk;
};

/** @} */

#endif /* DOTS_EVENTS_H */
