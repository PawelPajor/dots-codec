/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file reader.h
 * The reader.
 */

#ifndef DOTS_READER_H
#define DOTS_READER_H

#include <stddef.h>
#include <stdint.h>

#include "events.h"
#include "leb128.h"
#include "utf8.h"

/**
 * @defgroup reader Reader
 *
 * An incremental (push) parser. The caller feeds the stream in chunks
 * of any size, in order, and receives one event per call. The reader
 * allocates nothing and never holds the stream.
 *
 * @code
 * struct dots_evt_reader reader;
 * struct dots_evt_event event;
 *
 * dots_evt_reader_init(&reader);
 * while (size > 0) {
 *   size_t used = dots_evt_reader_feed(&reader, data, size, &event);
 *
 *   data += used;
 *   size -= used;
 *   ... handle event, stop on END_OF_STREAM or ERROR ...
 * }
 * dots_evt_reader_finish(&reader, &event);   at the end of input
 * @endcode
 *
 * @{
 */

/** The states of a reader: the part of the stream it reads next. */
enum dots_detail_evt_state {
  DOTS_DETAIL_EVT_STATE_FOURCC,
  DOTS_DETAIL_EVT_STATE_MAJOR,
  DOTS_DETAIL_EVT_STATE_MINOR,
  DOTS_DETAIL_EVT_STATE_UPDATE,
  DOTS_DETAIL_EVT_STATE_COLUMNS,
  DOTS_DETAIL_EVT_STATE_ROWS,
  DOTS_DETAIL_EVT_STATE_FRAME_RATE,

  /** a frame, or end-of-stream */
  DOTS_DETAIL_EVT_STATE_FRAME,

  /** a run, or end-of-blocks */
  DOTS_DETAIL_EVT_STATE_BLOCKS,

  /** a run, or end-of-text */
  DOTS_DETAIL_EVT_STATE_TEXT,

  DOTS_DETAIL_EVT_STATE_X,
  DOTS_DETAIL_EVT_STATE_Y,
  DOTS_DETAIL_EVT_STATE_COUNT,
  DOTS_DETAIL_EVT_STATE_DATA,

  /** nothing: the stream has ended */
  DOTS_DETAIL_EVT_STATE_END,

  DOTS_DETAIL_EVT_STATE_ERROR
};

/** The run being read. */
struct dots_detail_evt_run {
  struct dots_evt_run head; /**< its layer, position and count */
  uint64_t offset;          /**< its offset */
  uint64_t data_left;       /**< its data octets not yet read */
  uint64_t cells_left;      /**< the cells left in its row */
};

/** The state of a reader: private, it may change at any time. */
struct dots_detail_evt_reader_prv {
  enum dots_detail_evt_state state;
  uint64_t offset;
  struct dots_header header;
  struct dots_detail_evt_run run;
  struct dots_detail_evt_leb128_reader leb128;
  struct dots_detail_evt_utf8 utf8;
  struct dots_evt_event error;
};

/** A reader. */
struct dots_evt_reader {
  struct dots_detail_evt_reader_prv prv; /**< private */
};

/**
 * Starts reading a stream.
 *
 * @param reader the reader
 */
void dots_evt_reader_init(struct dots_evt_reader *reader);

/**
 * Reads the input up to the next event. DOTS_EVT_EVENT_NONE means all
 * input is used and more is needed. A chunk points into the input or
 * into the reader, and is valid until the next call; in the text layer
 * it holds only whole, well-formed UTF-8 sequences. After
 * DOTS_EVT_EVENT_END_OF_STREAM, which means the stream is well-formed, it
 * uses all input and ignores it (STR-2). After DOTS_EVT_EVENT_ERROR it uses
 * nothing and gives the same error.
 *
 * @param reader the reader
 * @param data the next octets of the stream
 * @param size the number of octets at data
 * @param[out] event the event
 * @return the number of octets used
 */
size_t dots_evt_reader_feed(struct dots_evt_reader *reader,
                            const unsigned char *data, size_t size,
                            struct dots_evt_event *event);

/**
 * Ends the input. Gives DOTS_EVT_EVENT_END_OF_STREAM if the stream ended,
 * otherwise the error: INVALID_TEXT if a text run cut short ends
 * inside a sequence (ERR-5), else TRUNCATED at the end of the stream, or
 * the error already found.
 *
 * @param reader the reader
 * @param[out] event the event
 */
void dots_evt_reader_finish(struct dots_evt_reader *reader,
                            struct dots_evt_event *event);

/** @} */

#endif /* DOTS_READER_H */
