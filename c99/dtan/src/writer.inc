/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file writer.inc
 * The writer.
 */

#ifndef DTAN_WRITER_INC
#define DTAN_WRITER_INC

#include "leb128.inc"
#include "reader.inc"
#include "writer.h"

/**
 * Encodes an event other than a chunk.
 *
 * @param event the event
 * @param[out] out where its octets go: room for DTAN_EVT_WRITER_MAX
 * @return the number of octets
 */
static size_t dtan_detail_evt_encode(const struct dtan_evt_event *event,
                                     unsigned char *out) {
  size_t size = 0;
  size_t i;

  switch (event->type) {
  case DTAN_EVT_EVENT_HEADER:
    for (i = 0; i < sizeof dtan_detail_evt_fourcc; ++i) {
      out[i] = dtan_detail_evt_fourcc[i];
    }
    size = sizeof dtan_detail_evt_fourcc;
    size +=
        dtan_detail_evt_leb128_write(event->header.version.major, out + size);
    size +=
        dtan_detail_evt_leb128_write(event->header.version.minor, out + size);
    size +=
        dtan_detail_evt_leb128_write(event->header.version.update, out + size);
    size +=
        dtan_detail_evt_leb128_write(event->header.dimensions.x, out + size);
    size +=
        dtan_detail_evt_leb128_write(event->header.dimensions.y, out + size);
    size += dtan_detail_evt_leb128_write(event->header.frame_rate, out + size);
    break;
  case DTAN_EVT_EVENT_FRAME:
    if (event->clear) {
      out[0] = DTAN_DETAIL_EVT_CLEAR;
      size = 1;
    }
    break;
  case DTAN_EVT_EVENT_RUN:
    out[0] = DTAN_DETAIL_EVT_START_OF_RUN;
    size = 1;
    size += dtan_detail_evt_leb128_write(event->run.x, out + size);
    size += dtan_detail_evt_leb128_write(event->run.y, out + size);
    size += dtan_detail_evt_leb128_write(event->run.count, out + size);
    break;
  case DTAN_EVT_EVENT_END_OF_BLOCKS:
    out[0] = DTAN_DETAIL_EVT_END_OF_BLOCKS;
    size = 1;
    break;
  case DTAN_EVT_EVENT_END_OF_TEXT:
    out[0] = DTAN_DETAIL_EVT_END_OF_TEXT;
    size = 1;
    break;
  case DTAN_EVT_EVENT_END_OF_STREAM:
    out[0] = DTAN_DETAIL_EVT_END_OF_STREAM;
    size = 1;
    break;
  case DTAN_EVT_EVENT_NONE:
  case DTAN_EVT_EVENT_CHUNK:
  case DTAN_EVT_EVENT_ERROR:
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
dtan_detail_evt_writer_allows(const struct dtan_detail_evt_writer_prv *prv,
                              const struct dtan_evt_event *event) {
  enum dtan_detail_evt_state state =
      prv->frame ? DTAN_DETAIL_EVT_STATE_BLOCKS : prv->reader.prv.state;

  switch (event->type) {
  case DTAN_EVT_EVENT_HEADER:
    return state == DTAN_DETAIL_EVT_STATE_FOURCC;
  case DTAN_EVT_EVENT_FRAME:
  case DTAN_EVT_EVENT_END_OF_STREAM:
    return state == DTAN_DETAIL_EVT_STATE_FRAME;
  case DTAN_EVT_EVENT_RUN:
    return event->run.text ? state == DTAN_DETAIL_EVT_STATE_TEXT
                           : state == DTAN_DETAIL_EVT_STATE_BLOCKS;
  case DTAN_EVT_EVENT_CHUNK:
    return state == DTAN_DETAIL_EVT_STATE_DATA;
  case DTAN_EVT_EVENT_END_OF_BLOCKS:
    return state == DTAN_DETAIL_EVT_STATE_BLOCKS;
  case DTAN_EVT_EVENT_END_OF_TEXT:
    return state == DTAN_DETAIL_EVT_STATE_TEXT;
  case DTAN_EVT_EVENT_NONE:
  case DTAN_EVT_EVENT_ERROR:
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
 * @return DTAN_OK, or the code of the error
 */
static enum dtan_code dtan_detail_evt_check(struct dtan_evt_reader *reader,
                                            const unsigned char *octets,
                                            size_t size) {
  struct dtan_evt_event event;
  size_t used = 0;

  while (used < size) {
    used += dtan_evt_reader_feed(reader, octets + used, size - used, &event);
    if (event.type == DTAN_EVT_EVENT_ERROR) {
      return event.code;
    }
  }
  return DTAN_OK;
}

/**
 * Whether the current run can still end well-formed: its data left
 * fits the cells left in its row (DEC-5), and in the text layer
 * completes the sequence in progress (DEC-3). A character takes at
 * most DTAN_DETAIL_UTF8_MAX octets.
 *
 * @param prv the reader's state
 * @return DTAN_OK, or the code of the requirement no data can satisfy
 */
static enum dtan_code
dtan_detail_evt_completable(const struct dtan_detail_evt_reader_prv *prv) {
  uint64_t data = prv->run.data_left;
  uint64_t cells = prv->run.cells_left;
  uint64_t fewest; /* the fewest characters data octets make */

  if (prv->state != DTAN_DETAIL_EVT_STATE_DATA) {
    return DTAN_OK; /* no run, or it has ended */
  }
  if (!prv->run.head.text) {
    return data <= cells ? DTAN_OK : DTAN_OUTSIDE_GRID;
  }
  if (prv->utf8.size < prv->utf8.length) {
    unsigned need = prv->utf8.length - prv->utf8.size;

    if (data < need) {
      return DTAN_INVALID_TEXT;
    }
    if (cells == 0) {
      return DTAN_OUTSIDE_GRID;
    }
    data -= need;
    --cells;
  }
  fewest = data / DTAN_DETAIL_UTF8_MAX + (data % DTAN_DETAIL_UTF8_MAX != 0);
  return fewest <= cells ? DTAN_OK : DTAN_OUTSIDE_GRID;
}

void dtan_evt_writer_init(struct dtan_evt_writer *writer) {
  static const struct dtan_evt_writer initial = DTAN_DETAIL_ZERO;

  *writer = initial;
}

struct dtan_evt_writer_result
dtan_evt_writer_put(struct dtan_evt_writer *writer,
                    const struct dtan_evt_event *event, unsigned char *out,
                    size_t capacity) {
  static const struct dtan_evt_writer_result none = DTAN_DETAIL_ZERO;
  struct dtan_detail_evt_writer_prv *prv = &writer->prv;
  struct dtan_evt_writer_result result = none;
  unsigned char encoded[DTAN_EVT_WRITER_MAX];
  const unsigned char *octets = encoded;
  struct dtan_evt_reader reader;
  bool chunk = event->type == DTAN_EVT_EVENT_CHUNK;
  size_t size;
  size_t i;

  if (!dtan_detail_evt_writer_allows(prv, event)) {
    result.status = DTAN_EVT_WRITER_OUT_OF_ORDER;
    return result;
  }
  if (chunk) {
    if (event->chunk.size > prv->reader.prv.run.data_left) {
      result.status = DTAN_EVT_WRITER_PAST_COUNT;
      return result;
    }
    octets = event->chunk.octets;
    size = event->chunk.size;
  } else {
    size = dtan_detail_evt_encode(event, encoded);
  }
  if (!chunk && size > capacity) {
    result.status = DTAN_EVT_WRITER_NO_SPACE;
    return result;
  }
  reader = prv->reader;
  result.code = dtan_detail_evt_check(&reader, octets, size);
  if (result.code == DTAN_OK) {
    result.code = dtan_detail_evt_completable(&reader.prv);
  }
  if (result.code != DTAN_OK) {
    result.status = DTAN_EVT_WRITER_ILL_FORMED;
    return result;
  }
  prv->reader = reader;
  prv->frame = event->type == DTAN_EVT_EVENT_FRAME && !event->clear;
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

#endif /* DTAN_WRITER_INC */
