/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file events.h
 * The events of a stream: what the reader gives and the writer takes.
 */

#ifndef DTAN_EVENTS_H
#define DTAN_EVENTS_H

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
enum dtan_evt_event_type {
  /** no event */
  DTAN_EVT_EVENT_NONE,
  /** the header: event.header */
  DTAN_EVT_EVENT_HEADER,
  /** the start of a frame: event.clear */
  DTAN_EVT_EVENT_FRAME,
  /** the start of a run: event.run */
  DTAN_EVT_EVENT_RUN,
  /** octets of the current run: event.chunk */
  DTAN_EVT_EVENT_CHUNK,
  /** the end of the block layer */
  DTAN_EVT_EVENT_END_OF_BLOCKS,
  /** the end of the text layer and the frame */
  DTAN_EVT_EVENT_END_OF_TEXT,
  /** the end of the stream */
  DTAN_EVT_EVENT_END_OF_STREAM,
  /** an error: event.code */
  DTAN_EVT_EVENT_ERROR
};

/** A version (Section 4.3). */
struct dtan_version {
  uint64_t major;
  uint64_t minor;
  uint64_t update;
};

/** 2D coordinates (Section 4.4). */
struct dtan_coordinates {
  uint64_t x;
  uint64_t y;
};

/** The header of a stream (Section 5). */
struct dtan_header {
  /**
   * dtan-version. Not named dtan_version: in C++, a member named after
   * its type changes the meaning of that name in the struct.
   */
  struct dtan_version version;
  struct dtan_coordinates dimensions; /**< columns, rows */
  uint64_t frame_rate;
};

/** The start of a run. */
struct dtan_evt_run {
  bool text; /**< in the text layer, else in the block layer */
  uint64_t x;
  uint64_t y;
  uint64_t count;
};

/** A piece of the data of the current run. */
struct dtan_evt_chunk {
  const unsigned char *octets;
  size_t size;
};

/** An event. Its type says which members hold it. */
struct dtan_evt_event {
  enum dtan_evt_event_type type;
  uint64_t offset; /**< the offset of the event, or of the error */
  enum dtan_code code;
  bool clear; /**< the frame starts with a clear */
  struct dtan_header header;
  struct dtan_evt_run run;
  struct dtan_evt_chunk chunk;
};

/** @} */

#endif /* DTAN_EVENTS_H */
