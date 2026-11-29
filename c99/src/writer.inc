/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file writer.inc
 * The writer.
 */

#ifndef DOTS_WRITER_INC
#define DOTS_WRITER_INC

#include "leb128.inc"
#include "reader.inc"
#include "writer.h"

/**
 * Encodes an event other than a chunk.
 *
 * @param event the event
 * @param[out] out where its octets go: room for DOTS_EVT_WRITER_MAX
 * @return the number of octets
 */
static size_t dots_detail_evt_encode(const struct dots_evt_event *event,
                                     unsigned char *out) {
  size_t size = 0;
  size_t i;

  switch (event->type) {
  case DOTS_EVT_EVENT_HEADER:
    for (i = 0; i < sizeof dots_detail_evt_fourcc; ++i) {
      out[i] = dots_detail_evt_fourcc[i];
    }
    size = sizeof dots_detail_evt_fourcc;
    size +=
        dots_detail_evt_leb128_write(event->header.version.major, out + size);
    size +=
        dots_detail_evt_leb128_write(event->header.version.minor, out + size);
    size +=
        dots_detail_evt_leb128_write(event->header.version.update, out + size);
    size += dots_detail_evt_leb128_write(event->header.flags, out + size);
    size +=
        dots_detail_evt_leb128_write(event->header.dimensions.x, out + size);
    size +=
        dots_detail_evt_leb128_write(event->header.dimensions.y, out + size);
    size += dots_detail_evt_leb128_write(event->header.frame_rate, out + size);
    break;
  case DOTS_EVT_EVENT_FRAME:
    if (event->clear) {
      out[0] = DOTS_DETAIL_EVT_CLEAR;
      size = 1;
    }
    break;
  case DOTS_EVT_EVENT_RUN:
    out[0] = DOTS_DETAIL_EVT_START_OF_RUN;
    size = 1;
    size += dots_detail_evt_leb128_write(event->run.x, out + size);
    size += dots_detail_evt_leb128_write(event->run.y, out + size);
    size += dots_detail_evt_leb128_write(event->run.count, out + size);
    break;
  case DOTS_EVT_EVENT_END_OF_BLOCKS:
    out[0] = DOTS_DETAIL_EVT_END_OF_BLOCKS;
    size = 1;
    break;
  case DOTS_EVT_EVENT_END_OF_TEXT:
    out[0] = DOTS_DETAIL_EVT_END_OF_TEXT;
    size = 1;
    break;
  case DOTS_EVT_EVENT_END_OF_STREAM:
    out[0] = DOTS_DETAIL_EVT_END_OF_STREAM;
    size = 1;
    break;
  case DOTS_EVT_EVENT_NONE:
  case DOTS_EVT_EVENT_CHUNK:
  case DOTS_EVT_EVENT_ERROR:
    break; /* not reached: no such event is encoded */
  }
  return size;
}

/**
 * Whether the stream written so far may go on with an event of the
 * type of the event, in the layer it names.
 *
 * @param prv the writer's state
 * @param event the event
 * @return whether it may
 */
static bool
dots_detail_evt_writer_allows(const struct dots_detail_evt_writer_prv *prv,
                              const struct dots_evt_event *event) {
  enum dots_detail_evt_state state =
      prv->frame ? DOTS_DETAIL_EVT_STATE_BLOCKS : prv->reader.prv.state;

  switch (event->type) {
  case DOTS_EVT_EVENT_HEADER:
    return state == DOTS_DETAIL_EVT_STATE_FOURCC;
  case DOTS_EVT_EVENT_FRAME:
  case DOTS_EVT_EVENT_END_OF_STREAM:
    return state == DOTS_DETAIL_EVT_STATE_FRAME;
  case DOTS_EVT_EVENT_RUN:
    return event->run.text ? state == DOTS_DETAIL_EVT_STATE_TEXT
                           : state == DOTS_DETAIL_EVT_STATE_BLOCKS;
  case DOTS_EVT_EVENT_CHUNK:
    return state == DOTS_DETAIL_EVT_STATE_DATA;
  case DOTS_EVT_EVENT_END_OF_BLOCKS:
    return state == DOTS_DETAIL_EVT_STATE_BLOCKS;
  case DOTS_EVT_EVENT_END_OF_TEXT:
    return state == DOTS_DETAIL_EVT_STATE_TEXT;
  case DOTS_EVT_EVENT_NONE:
  case DOTS_EVT_EVENT_ERROR:
    return false;
  }
  return false;
}

/**
 * Feeds octets to a reader, all of them unless it gives an error.
 *
 * @param reader the reader
 * @param octets the octets
 * @param size the number of octets
 * @return DOTS_OK, or the code of the error
 */
static enum dots_code dots_detail_evt_check(struct dots_evt_reader *reader,
                                            const unsigned char *octets,
                                            size_t size) {
  struct dots_evt_event event;
  size_t used = 0;

  while (used < size) {
    used += dots_evt_reader_feed(reader, octets + used, size - used, &event);
    if (event.type == DOTS_EVT_EVENT_ERROR) {
      return event.code;
    }
  }
  return DOTS_OK;
}

/**
 * Whether the current run can still end well-formed: its data left
 * fits the cells left in its row (DEC-5), and in the text layer
 * completes the sequence in progress (DEC-3). A character takes at
 * most DOTS_DETAIL_UTF8_MAX octets.
 *
 * @param prv the reader's state
 * @return DOTS_OK, or the code of the requirement no data can satisfy
 */
static enum dots_code
dots_detail_evt_completable(const struct dots_detail_evt_reader_prv *prv) {
  uint64_t data = prv->run.data_left;
  uint64_t cells = prv->run.cells_left;
  uint64_t fewest; /* the fewest characters data octets make */

  if (prv->state != DOTS_DETAIL_EVT_STATE_DATA) {
    return DOTS_OK; /* no run, or it has ended */
  }
  if (!prv->run.head.text) {
    return data <= cells ? DOTS_OK : DOTS_OUTSIDE_GRID;
  }
  if (prv->utf8.size < prv->utf8.length) {
    unsigned need = prv->utf8.length - prv->utf8.size;

    if (data < need) {
      return DOTS_INVALID_TEXT;
    }
    if (cells == 0) {
      return DOTS_OUTSIDE_GRID;
    }
    data -= need;
    --cells;
  }
  fewest = data / DOTS_DETAIL_UTF8_MAX + (data % DOTS_DETAIL_UTF8_MAX != 0);
  return fewest <= cells ? DOTS_OK : DOTS_OUTSIDE_GRID;
}

void dots_evt_writer_init(struct dots_evt_writer *writer) {
  static const struct dots_evt_writer initial = DOTS_DETAIL_ZERO;

  *writer = initial;
}

struct dots_evt_writer_result
dots_evt_writer_put(struct dots_evt_writer *writer,
                    const struct dots_evt_event *event, unsigned char *out,
                    size_t capacity) {
  static const struct dots_evt_writer_result none = DOTS_DETAIL_ZERO;
  struct dots_detail_evt_writer_prv *prv = &writer->prv;
  struct dots_evt_writer_result result = none;
  unsigned char encoded[DOTS_EVT_WRITER_MAX];
  const unsigned char *octets = encoded;
  struct dots_evt_reader reader;
  bool chunk = event->type == DOTS_EVT_EVENT_CHUNK;
  size_t size;
  size_t i;

  if (!dots_detail_evt_writer_allows(prv, event)) {
    result.status = DOTS_EVT_WRITER_OUT_OF_ORDER;
    return result;
  }
  if (chunk) {
    if (event->chunk.size > prv->reader.prv.run.data_left) {
      result.status = DOTS_EVT_WRITER_PAST_COUNT;
      return result;
    }
    octets = event->chunk.octets;
    size = event->chunk.size;
  } else {
    size = dots_detail_evt_encode(event, encoded);
  }
  if (!chunk && size > capacity) {
    result.status = DOTS_EVT_WRITER_NO_SPACE;
    return result;
  }
  reader = prv->reader;
  result.code = dots_detail_evt_check(&reader, octets, size);
  if (result.code == DOTS_OK) {
    result.code = dots_detail_evt_completable(&reader.prv);
  }
  if (result.code != DOTS_OK) {
    result.status = DOTS_EVT_WRITER_ILL_FORMED;
    return result;
  }
  prv->reader = reader;
  prv->frame = event->type == DOTS_EVT_EVENT_FRAME && !event->clear;
  if (!chunk) {
    for (i = 0; i < size; ++i) {
      out[i] = octets[i];
    }
    octets = out;
  }
  result.octets = octets;
  result.size = size;
  return result;
}

#endif /* DOTS_WRITER_INC */
