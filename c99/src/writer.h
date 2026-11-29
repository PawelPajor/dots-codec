/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file writer.h
 * The writer.
 */

#ifndef DOTS_WRITER_H
#define DOTS_WRITER_H

#include <stdbool.h>
#include <stddef.h>

#include "events.h"
#include "reader.h"

/**
 * @defgroup writer Writer
 *
 * Encodes events into a stream, one call per event, in a buffer the
 * caller provides. A chunk is checked, not copied: its octets are its
 * own. It refuses any event that would make the stream ill-formed
 * (CNF-1), and then writes nothing and keeps its state. The writer
 * allocates nothing and never holds the stream.
 *
 * @code
 * struct dots_evt_writer writer;
 * struct dots_evt_writer_result result;
 *
 * dots_evt_writer_init(&writer);
 * for each event, up to END_OF_STREAM:
 *   result = dots_evt_writer_put(&writer, &event, out, sizeof out);
 *   ... on DOTS_EVT_WRITER_OK, the next result.size octets of the stream
 *       are at result.octets ...
 * @endcode
 *
 * @{
 */

/** The most octets an event other than a chunk is written as. */
#define DOTS_EVT_WRITER_MAX 74

/** What the writer did with an event. */
enum dots_evt_writer_status {
  /** the event is written */
  DOTS_EVT_WRITER_OK,
  /** it breaks a stream requirement: code */
  DOTS_EVT_WRITER_ILL_FORMED,
  /** the stream has no such event next */
  DOTS_EVT_WRITER_OUT_OF_ORDER,
  /** a chunk past the count of its run */
  DOTS_EVT_WRITER_PAST_COUNT,
  /** an event but a chunk whose octets do not fit the capacity */
  DOTS_EVT_WRITER_NO_SPACE
};

/** The result of a call of the writer. */
struct dots_evt_writer_result {
  enum dots_evt_writer_status status;
  enum dots_code code; /**< the code of the requirement, if ILL_FORMED */
  /** the event's octets: in out, or a chunk's own; NULL if refused */
  const unsigned char *octets;
  size_t size; /**< the number of octets at octets */
};

/** The state of a writer: private, it may change at any time. */
struct dots_detail_evt_writer_prv {
  struct dots_evt_reader reader; /**< has read every octet written */
  bool frame; /**< a frame without a clear has started, none of it written */
};

/** A writer. */
struct dots_evt_writer {
  struct dots_detail_evt_writer_prv prv; /**< private */
};

/**
 * Starts writing a stream.
 *
 * @param writer the writer
 */
void dots_evt_writer_init(struct dots_evt_writer *writer);

/**
 * Writes an event. A frame without a clear is written as nothing: its
 * first octet belongs to its block layer. A chunk of the text layer may
 * end inside a UTF-8 sequence, which the next chunk continues. A run
 * or a chunk after which no data can end the run well-formed is
 * refused: blocks past the row, more than 4 octets per cell left of
 * text, or too few octets for the sequence in progress. The
 * offset, and the members the type of the event does not name, are
 * ignored.
 *
 * @param writer the writer
 * @param event the event
 * @param[out] out where the octets of any event but a chunk go
 * @param capacity the number of octets out holds: DOTS_EVT_WRITER_MAX is
 *        enough for any event; a chunk uses none
 * @return DOTS_EVT_WRITER_OK and where the event's octets are, or a
 *         refusal
 */
struct dots_evt_writer_result
dots_evt_writer_put(struct dots_evt_writer *writer,
                    const struct dots_evt_event *event, unsigned char *out,
                    size_t capacity);

/** @} */

#endif /* DOTS_WRITER_H */
