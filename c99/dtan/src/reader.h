/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file reader.h
 * The reader.
 */

#ifndef DTAN_READER_H
#define DTAN_READER_H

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
 * struct dtan_evt_reader reader;
 * struct dtan_evt_event event;
 *
 * dtan_evt_reader_init(&reader);
 * while (size > 0) {
 *   size_t used = dtan_evt_reader_feed(&reader, data, size, &event);
 *
 *   data += used;
 *   size -= used;
 *   ... handle event, stop on END_OF_STREAM or ERROR ...
 * }
 * dtan_evt_reader_finish(&reader, &event);   at the end of input
 * @endcode
 *
 * @{
 */

/** The states of a reader: the part of the stream it reads next. */
enum dtan_detail_evt_state {
  DTAN_DETAIL_EVT_STATE_FOURCC,
  DTAN_DETAIL_EVT_STATE_MAJOR,
  DTAN_DETAIL_EVT_STATE_MINOR,
  DTAN_DETAIL_EVT_STATE_UPDATE,
  DTAN_DETAIL_EVT_STATE_COLUMNS,
  DTAN_DETAIL_EVT_STATE_ROWS,
  DTAN_DETAIL_EVT_STATE_FRAME_RATE,

  /** a frame, or end-of-stream */
  DTAN_DETAIL_EVT_STATE_FRAME,

  /** a run, or end-of-blocks */
  DTAN_DETAIL_EVT_STATE_BLOCKS,

  /** a run, or end-of-text */
  DTAN_DETAIL_EVT_STATE_TEXT,

  DTAN_DETAIL_EVT_STATE_X,
  DTAN_DETAIL_EVT_STATE_Y,
  DTAN_DETAIL_EVT_STATE_COUNT,
  DTAN_DETAIL_EVT_STATE_DATA,

  /** nothing: the stream has ended */
  DTAN_DETAIL_EVT_STATE_END,

  DTAN_DETAIL_EVT_STATE_ERROR
};

/** The run being read. */
struct dtan_detail_evt_run {
  struct dtan_evt_run head; /**< its layer, position and count */
  uint64_t offset;          /**< its offset */
  uint64_t data_left;       /**< its data octets not yet read */
  uint64_t cells_left;      /**< the cells left in its row */
};

/** The state of a reader: private, it may change at any time. */
struct dtan_detail_evt_reader_prv {
  enum dtan_detail_evt_state state;
  uint64_t offset;
  struct dtan_header header;
  struct dtan_detail_evt_run run;
  struct dtan_detail_evt_leb128_reader leb128;
  struct dtan_detail_evt_utf8 utf8;
  struct dtan_evt_event error;
};

/** A reader. */
struct dtan_evt_reader {
  struct dtan_detail_evt_reader_prv prv; /**< private */
};

/**
 * Starts reading a stream.
 *
 * @param reader the reader
 */
void dtan_evt_reader_init(struct dtan_evt_reader *reader);

/**
 * Reads the input up to the next event. DTAN_EVT_EVENT_NONE means all
 * input is used and more is needed. A chunk points into the input or
 * into the reader, and is valid until the next call; in the text layer
 * it holds only whole, well-formed UTF-8 sequences. After
 * DTAN_EVT_EVENT_END_OF_STREAM, which means the stream is well-formed, it
 * uses all input and ignores it (STR-2). After DTAN_EVT_EVENT_ERROR it uses
 * nothing and gives the same error.
 *
 * @param reader the reader
 * @param data the next octets of the stream
 * @param size the number of octets at data
 * @param[out] event the event
 * @return the number of octets used
 */
size_t dtan_evt_reader_feed(struct dtan_evt_reader *reader,
                            const unsigned char *data, size_t size,
                            struct dtan_evt_event *event);

/**
 * Ends the input. Gives DTAN_EVT_EVENT_END_OF_STREAM if the stream ended,
 * otherwise the error: INVALID_TEXT if a text run cut short ends
 * inside a sequence (ERR-5), else TRUNCATED at the end of the stream, or
 * the error already found.
 *
 * @param reader the reader
 * @param[out] event the event
 */
void dtan_evt_reader_finish(struct dtan_evt_reader *reader,
                            struct dtan_evt_event *event);

/** @} */

#endif /* DTAN_READER_H */
