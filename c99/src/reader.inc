/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file reader.inc
 * The reader.
 */

#ifndef DOTS_READER_INC
#define DOTS_READER_INC

#include "leb128.inc"
#include "reader.h"
#include "utf8.inc"

/** The tokens (Section 4.2). */
enum dots_detail_evt_token {
  DOTS_DETAIL_EVT_CLEAR = 0x01,
  DOTS_DETAIL_EVT_START_OF_RUN = 0x02,
  DOTS_DETAIL_EVT_END_OF_BLOCKS = 0xFE,
  DOTS_DETAIL_EVT_END_OF_TEXT = 0xFD,
  DOTS_DETAIL_EVT_END_OF_STREAM = 0xFF
};

/** The fourcc (Section 5). */
static const unsigned char dots_detail_evt_fourcc[4] = {0x64, 0x6F, 0x74, 0x73};

/**
 * Gives an error, from now on.
 *
 * @param prv the reader's state
 * @param code the code of the error
 * @param offset the offset of the error
 * @param[out] event the error
 * @return 0, the number of octets used
 */
static size_t dots_detail_evt_fail(struct dots_detail_evt_reader_prv *prv,
                                   enum dots_code code, uint64_t offset,
                                   struct dots_evt_event *event) {
  prv->state = DOTS_DETAIL_EVT_STATE_ERROR;
  prv->error.type = DOTS_EVT_EVENT_ERROR;
  prv->error.code = code;
  prv->error.offset = offset;
  *event = prv->error;
  return 0;
}

/**
 * Uses a token and gives its event.
 *
 * @param prv the reader's state
 * @param type the type of the event
 * @param next the next state
 * @param[out] event the event
 * @return 1, the number of octets used
 */
static size_t dots_detail_evt_token(struct dots_detail_evt_reader_prv *prv,
                                    enum dots_evt_event_type type,
                                    enum dots_detail_evt_state next,
                                    struct dots_evt_event *event) {
  event->type = type;
  event->offset = prv->offset;
  prv->state = next;
  ++prv->offset;
  return 1;
}

/**
 * The state after the current run: its layer.
 *
 * @param prv the reader's state
 * @return the state
 */
static enum dots_detail_evt_state
dots_detail_evt_layer(const struct dots_detail_evt_reader_prv *prv) {
  return prv->run.head.text ? DOTS_DETAIL_EVT_STATE_TEXT
                            : DOTS_DETAIL_EVT_STATE_BLOCKS;
}

/**
 * Reads an octet of the fourcc.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t
dots_detail_evt_read_fourcc(struct dots_detail_evt_reader_prv *prv,
                            unsigned char octet, struct dots_evt_event *event) {
  if (octet != dots_detail_evt_fourcc[prv->offset]) {
    return dots_detail_evt_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  prv->state = prv->offset + 1 == sizeof dots_detail_evt_fourcc
                   ? DOTS_DETAIL_EVT_STATE_MAJOR
                   : DOTS_DETAIL_EVT_STATE_FOURCC;
  ++prv->offset;
  return 1;
}

/**
 * Reads an octet of a leb128 field: the header, or the start of a run.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_evt_read_field(struct dots_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dots_evt_event *event) {
  enum dots_detail_evt_leb128_reader_result result =
      dots_detail_evt_leb128_read(&prv->leb128, octet, prv->offset);
  uint64_t value = prv->leb128.value;

  if (result == DOTS_DETAIL_EVT_LEB128_READER_MALFORMED) {
    return dots_detail_evt_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  if (result == DOTS_DETAIL_EVT_LEB128_READER_TOO_LARGE) {
    return dots_detail_evt_fail(prv, DOTS_TOO_LARGE, prv->leb128.offset, event);
  }
  ++prv->offset;
  if (result == DOTS_DETAIL_EVT_LEB128_READER_MORE) {
    return 1;
  }
  switch (prv->state) {
  case DOTS_DETAIL_EVT_STATE_MAJOR:
    if (value != DOTS_SPEC_MAJOR) {
      return dots_detail_evt_fail(prv, DOTS_UNSUPPORTED_VERSION,
                                  prv->leb128.offset, event);
    }
    prv->header.version.major = value;
    prv->state = DOTS_DETAIL_EVT_STATE_MINOR;
    break;
  case DOTS_DETAIL_EVT_STATE_MINOR:
    if (value != DOTS_SPEC_MINOR) {
      return dots_detail_evt_fail(prv, DOTS_UNSUPPORTED_VERSION,
                                  prv->leb128.offset, event);
    }
    prv->header.version.minor = value;
    prv->state = DOTS_DETAIL_EVT_STATE_UPDATE;
    break;
  case DOTS_DETAIL_EVT_STATE_UPDATE:
    prv->header.version.update = value;
    prv->state = DOTS_DETAIL_EVT_STATE_FLAGS;
    break;
  case DOTS_DETAIL_EVT_STATE_FLAGS:
    if (value > 1) {
      return dots_detail_evt_fail(prv, DOTS_INVALID_VALUE, prv->leb128.offset,
                                  event);
    }
    prv->header.flags = value;
    prv->state = DOTS_DETAIL_EVT_STATE_COLUMNS;
    break;
  case DOTS_DETAIL_EVT_STATE_COLUMNS:
    if (value == 0) {
      return dots_detail_evt_fail(prv, DOTS_INVALID_VALUE, prv->leb128.offset,
                                  event);
    }
    prv->header.dimensions.x = value;
    prv->state = DOTS_DETAIL_EVT_STATE_ROWS;
    break;
  case DOTS_DETAIL_EVT_STATE_ROWS:
    if (value == 0) {
      return dots_detail_evt_fail(prv, DOTS_INVALID_VALUE, prv->leb128.offset,
                                  event);
    }
    if (prv->header.dimensions.x > UINT64_MAX / value) {
      return dots_detail_evt_fail(prv, DOTS_TOO_LARGE, prv->leb128.offset,
                                  event);
    }
    prv->header.dimensions.y = value;
    prv->state = DOTS_DETAIL_EVT_STATE_FRAME_RATE;
    break;
  case DOTS_DETAIL_EVT_STATE_FRAME_RATE:
    prv->header.frame_rate = value;
    prv->state = DOTS_DETAIL_EVT_STATE_FRAME;
    event->type = DOTS_EVT_EVENT_HEADER;
    event->offset = 0;
    event->header = prv->header;
    break;
  case DOTS_DETAIL_EVT_STATE_X:
    if (value >= prv->header.dimensions.x) {
      return dots_detail_evt_fail(prv, DOTS_OUTSIDE_GRID, prv->leb128.offset,
                                  event);
    }
    prv->run.head.x = value;
    prv->run.cells_left = prv->header.dimensions.x - value;
    prv->state = DOTS_DETAIL_EVT_STATE_Y;
    break;
  case DOTS_DETAIL_EVT_STATE_Y:
    if (value >= prv->header.dimensions.y) {
      return dots_detail_evt_fail(prv, DOTS_OUTSIDE_GRID, prv->leb128.offset,
                                  event);
    }
    prv->run.head.y = value;
    prv->state = DOTS_DETAIL_EVT_STATE_COUNT;
    break;
  case DOTS_DETAIL_EVT_STATE_COUNT:
    prv->run.head.count = value;
    prv->run.data_left = value;
    prv->state =
        value == 0 ? dots_detail_evt_layer(prv) : DOTS_DETAIL_EVT_STATE_DATA;
    event->type = DOTS_EVT_EVENT_RUN;
    event->offset = prv->run.offset;
    event->run = prv->run.head;
    break;
  case DOTS_DETAIL_EVT_STATE_FOURCC:
  case DOTS_DETAIL_EVT_STATE_FRAME:
  case DOTS_DETAIL_EVT_STATE_BLOCKS:
  case DOTS_DETAIL_EVT_STATE_TEXT:
  case DOTS_DETAIL_EVT_STATE_DATA:
  case DOTS_DETAIL_EVT_STATE_END:
  case DOTS_DETAIL_EVT_STATE_ERROR:
    break; /* not reached: no field */
  }
  return 1;
}

/**
 * Reads the start of a frame, or end-of-stream. A token other than a
 * clear is left to the block layer.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_evt_read_frame(struct dots_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dots_evt_event *event) {
  if (octet == DOTS_DETAIL_EVT_END_OF_STREAM) {
    return dots_detail_evt_token(prv, DOTS_EVT_EVENT_END_OF_STREAM,
                                 DOTS_DETAIL_EVT_STATE_END, event);
  }
  if (octet == DOTS_DETAIL_EVT_CLEAR) {
    event->clear = true;
    return dots_detail_evt_token(prv, DOTS_EVT_EVENT_FRAME,
                                 DOTS_DETAIL_EVT_STATE_BLOCKS, event);
  }
  if (octet != DOTS_DETAIL_EVT_START_OF_RUN &&
      octet != DOTS_DETAIL_EVT_END_OF_BLOCKS) {
    return dots_detail_evt_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  event->type = DOTS_EVT_EVENT_FRAME;
  event->offset = prv->offset;
  prv->state = DOTS_DETAIL_EVT_STATE_BLOCKS;
  return 0;
}

/**
 * Reads the start of a run, or the end of the layer.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_evt_read_layer(struct dots_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dots_evt_event *event) {
  bool text = prv->state == DOTS_DETAIL_EVT_STATE_TEXT;

  if (octet == DOTS_DETAIL_EVT_START_OF_RUN) {
    if (text && !(prv->header.flags & 1)) {
      return dots_detail_evt_fail(prv, DOTS_UNEXPECTED_TEXT, prv->offset,
                                  event);
    }
    prv->run.head.text = text;
    prv->run.offset = prv->offset;
    prv->state = DOTS_DETAIL_EVT_STATE_X;
    ++prv->offset;
    return 1;
  }
  if (!text && octet == DOTS_DETAIL_EVT_END_OF_BLOCKS) {
    return dots_detail_evt_token(prv, DOTS_EVT_EVENT_END_OF_BLOCKS,
                                 DOTS_DETAIL_EVT_STATE_TEXT, event);
  }
  if (text && octet == DOTS_DETAIL_EVT_END_OF_TEXT) {
    return dots_detail_evt_token(prv, DOTS_EVT_EVENT_END_OF_TEXT,
                                 DOTS_DETAIL_EVT_STATE_FRAME, event);
  }
  return dots_detail_evt_fail(prv, DOTS_MALFORMED, prv->offset, event);
}

/**
 * Reads blocks of the current run, as much as the input and the row
 * hold (RUN-1, DEC-1, DEC-5).
 *
 * @param prv the reader's state
 * @param data the rest of the input
 * @param size the number of octets at data, at least 1
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t
dots_detail_evt_read_blocks(struct dots_detail_evt_reader_prv *prv,
                            const unsigned char *data, size_t size,
                            struct dots_evt_event *event) {
  uint64_t limit = prv->run.data_left < prv->run.cells_left
                       ? prv->run.data_left
                       : prv->run.cells_left;
  size_t used = limit < size ? (size_t)limit : size;

  if (limit == 0) {
    return dots_detail_evt_fail(prv, DOTS_OUTSIDE_GRID, prv->offset, event);
  }
  event->type = DOTS_EVT_EVENT_CHUNK;
  event->offset = prv->offset;
  event->chunk.octets = data;
  event->chunk.size = used;
  prv->run.data_left -= used;
  prv->run.cells_left -= used;
  prv->offset += used;
  prv->state = prv->run.data_left == 0 ? dots_detail_evt_layer(prv)
                                       : DOTS_DETAIL_EVT_STATE_DATA;
  return used;
}

/**
 * Reads characters of the current run, as much as the input and the
 * row hold (RUN-1, DEC-2, DEC-3, DEC-5). Gives a chunk of the whole
 * sequences in the input, or the one sequence begun in an earlier call,
 * which is in the reader. A sequence that ends past the input is kept
 * in the reader. Before an error, whole sequences are given first.
 *
 * @param prv the reader's state
 * @param data the rest of the input
 * @param size the number of octets at data, at least 1
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_evt_read_text(struct dots_detail_evt_reader_prv *prv,
                                        const unsigned char *data, size_t size,
                                        struct dots_evt_event *event) {
  size_t end = prv->run.data_left < size ? (size_t)prv->run.data_left : size;
  bool carried = prv->utf8.size < prv->utf8.length;
  uint64_t start = prv->offset;
  size_t used = 0;
  size_t whole = 0;
  enum dots_code code = DOTS_OK;

  while (used < end && code == DOTS_OK) {
    enum dots_detail_evt_utf8_result result =
        dots_detail_evt_utf8_push(&prv->utf8, data[used], prv->offset);

    if (result == DOTS_DETAIL_EVT_UTF8_INVALID) {
      code = DOTS_INVALID_TEXT;
    } else if (result == DOTS_DETAIL_EVT_UTF8_DONE &&
               prv->run.cells_left == 0) {
      code = DOTS_OUTSIDE_GRID;
    } else {
      ++used;
      ++prv->offset;
      --prv->run.data_left;
      if (result == DOTS_DETAIL_EVT_UTF8_DONE) {
        --prv->run.cells_left;
        whole = used;
        if (carried) {
          break;
        }
      }
    }
  }
  if (code == DOTS_OK && prv->run.data_left == 0 &&
      prv->utf8.size < prv->utf8.length) {
    code = DOTS_INVALID_TEXT; /* the run ends inside a sequence */
  }
  if (code != DOTS_OK && whole == 0) {
    return dots_detail_evt_fail(prv, code, prv->utf8.offset, event);
  }
  if (code != DOTS_OK) { /* the next call reads the rest again */
    prv->offset = start + whole;
    prv->run.data_left += used - whole;
    prv->utf8.size = 0;
    prv->utf8.length = 0;
    used = whole;
  }
  prv->state = prv->run.data_left == 0 ? dots_detail_evt_layer(prv)
                                       : DOTS_DETAIL_EVT_STATE_DATA;
  if (whole == 0) {
    return used; /* no event: a sequence goes on past the input */
  }
  event->type = DOTS_EVT_EVENT_CHUNK;
  if (carried) {
    event->offset = prv->utf8.offset;
    event->chunk.octets = prv->utf8.octets;
    event->chunk.size = prv->utf8.size;
  } else {
    event->offset = start;
    event->chunk.octets = data;
    event->chunk.size = whole;
  }
  return used;
}

void dots_evt_reader_init(struct dots_evt_reader *reader) {
  static const struct dots_evt_reader initial = DOTS_DETAIL_ZERO;

  *reader = initial;
}

size_t dots_evt_reader_feed(struct dots_evt_reader *reader,
                            const unsigned char *data, size_t size,
                            struct dots_evt_event *event) {
  static const struct dots_evt_event none = DOTS_DETAIL_ZERO;
  struct dots_detail_evt_reader_prv *prv = &reader->prv;
  size_t used = 0;

  if (prv->state == DOTS_DETAIL_EVT_STATE_ERROR) {
    *event = prv->error;
    return 0;
  }
  *event = none;
  if (prv->state == DOTS_DETAIL_EVT_STATE_END) {
    return size; /* STR-2 */
  }
  while (used < size && event->type == DOTS_EVT_EVENT_NONE) {
    unsigned char octet = data[used];

    switch (prv->state) {
    case DOTS_DETAIL_EVT_STATE_FOURCC:
      used += dots_detail_evt_read_fourcc(prv, octet, event);
      break;
    case DOTS_DETAIL_EVT_STATE_MAJOR:
    case DOTS_DETAIL_EVT_STATE_MINOR:
    case DOTS_DETAIL_EVT_STATE_UPDATE:
    case DOTS_DETAIL_EVT_STATE_FLAGS:
    case DOTS_DETAIL_EVT_STATE_COLUMNS:
    case DOTS_DETAIL_EVT_STATE_ROWS:
    case DOTS_DETAIL_EVT_STATE_FRAME_RATE:
    case DOTS_DETAIL_EVT_STATE_X:
    case DOTS_DETAIL_EVT_STATE_Y:
    case DOTS_DETAIL_EVT_STATE_COUNT:
      used += dots_detail_evt_read_field(prv, octet, event);
      break;
    case DOTS_DETAIL_EVT_STATE_FRAME:
      used += dots_detail_evt_read_frame(prv, octet, event);
      break;
    case DOTS_DETAIL_EVT_STATE_BLOCKS:
    case DOTS_DETAIL_EVT_STATE_TEXT:
      used += dots_detail_evt_read_layer(prv, octet, event);
      break;
    case DOTS_DETAIL_EVT_STATE_DATA:
      if (prv->run.head.text) {
        used += dots_detail_evt_read_text(prv, data + used, size - used, event);
      } else {
        used +=
            dots_detail_evt_read_blocks(prv, data + used, size - used, event);
      }
      break;
    case DOTS_DETAIL_EVT_STATE_END:
    case DOTS_DETAIL_EVT_STATE_ERROR:
      break; /* not reached: an event ends the loop */
    }
  }
  return used;
}

void dots_evt_reader_finish(struct dots_evt_reader *reader,
                            struct dots_evt_event *event) {
  static const struct dots_evt_event none = DOTS_DETAIL_ZERO;
  struct dots_detail_evt_reader_prv *prv = &reader->prv;

  if (prv->state == DOTS_DETAIL_EVT_STATE_ERROR) {
    *event = prv->error;
    return;
  }
  *event = none;
  if (prv->state == DOTS_DETAIL_EVT_STATE_END) {
    event->type = DOTS_EVT_EVENT_END_OF_STREAM;
    event->offset = prv->offset - 1; /* the end-of-stream token */
    return;
  }
  event->type = DOTS_EVT_EVENT_ERROR;
  event->code = DOTS_TRUNCATED;
  event->offset = prv->offset;
}

#endif /* DOTS_READER_INC */
