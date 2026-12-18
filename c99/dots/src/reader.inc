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

/** The tokens (Section 4.2). */
enum dots_detail_token {
  DOTS_DETAIL_CLEAR = 0x01,
  DOTS_DETAIL_START_OF_RUN = 0x02,
  DOTS_DETAIL_END_OF_BLOCKS = 0xFE,
  DOTS_DETAIL_END_OF_STREAM = 0xFF
};

/** The fourcc (Section 5). */
static const unsigned char dots_detail_fourcc[4] = {0x64, 0x6F, 0x74, 0x73};

/**
 * Gives an error, from now on.
 *
 * @param prv the reader's state
 * @param code the code of the error
 * @param offset the offset of the error
 * @param[out] event the error
 * @return 0, the number of octets used
 */
static size_t dots_detail_fail(struct dots_detail_reader_prv *prv,
                               enum dots_code code, uint64_t offset,
                               struct dots_event *event) {
  prv->state = DOTS_DETAIL_STATE_ERROR;
  prv->error.type = DOTS_EVENT_ERROR;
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
static size_t dots_detail_token(struct dots_detail_reader_prv *prv,
                                enum dots_event_type type,
                                enum dots_detail_state next,
                                struct dots_event *event) {
  event->type = type;
  event->offset = prv->offset;
  prv->state = next;
  ++prv->offset;
  return 1;
}

/**
 * Reads an octet of the fourcc.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_read_fourcc(struct dots_detail_reader_prv *prv,
                                      unsigned char octet,
                                      struct dots_event *event) {
  if (octet != dots_detail_fourcc[prv->offset]) {
    return dots_detail_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  prv->state = prv->offset + 1 == sizeof dots_detail_fourcc
                   ? DOTS_DETAIL_STATE_MAJOR
                   : DOTS_DETAIL_STATE_FOURCC;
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
static size_t dots_detail_read_field(struct dots_detail_reader_prv *prv,
                                     unsigned char octet,
                                     struct dots_event *event) {
  enum dots_detail_leb128_reader_result result =
      dots_detail_leb128_read(&prv->leb128, octet, prv->offset);
  uint64_t value = prv->leb128.value;

  if (result == DOTS_DETAIL_LEB128_READER_MALFORMED) {
    return dots_detail_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  if (result == DOTS_DETAIL_LEB128_READER_TOO_LARGE) {
    return dots_detail_fail(prv, DOTS_TOO_LARGE, prv->leb128.offset, event);
  }
  ++prv->offset;
  if (result == DOTS_DETAIL_LEB128_READER_MORE) {
    return 1;
  }
  switch (prv->state) {
  case DOTS_DETAIL_STATE_MAJOR:
    if (value != DOTS_SPEC_MAJOR) {
      return dots_detail_fail(prv, DOTS_UNSUPPORTED_VERSION, prv->leb128.offset,
                              event);
    }
    prv->header.version.major = value;
    prv->state = DOTS_DETAIL_STATE_MINOR;
    break;
  case DOTS_DETAIL_STATE_MINOR:
    if (value != DOTS_SPEC_MINOR) {
      return dots_detail_fail(prv, DOTS_UNSUPPORTED_VERSION, prv->leb128.offset,
                              event);
    }
    prv->header.version.minor = value;
    prv->state = DOTS_DETAIL_STATE_UPDATE;
    break;
  case DOTS_DETAIL_STATE_UPDATE:
    prv->header.version.update = value;
    prv->state = DOTS_DETAIL_STATE_COLUMNS;
    break;
  case DOTS_DETAIL_STATE_COLUMNS:
    if (value == 0) {
      return dots_detail_fail(prv, DOTS_INVALID_VALUE, prv->leb128.offset,
                              event);
    }
    prv->header.dimensions.x = value;
    prv->state = DOTS_DETAIL_STATE_ROWS;
    break;
  case DOTS_DETAIL_STATE_ROWS:
    if (value == 0) {
      return dots_detail_fail(prv, DOTS_INVALID_VALUE, prv->leb128.offset,
                              event);
    }
    if (prv->header.dimensions.x > UINT64_MAX / value) {
      return dots_detail_fail(prv, DOTS_TOO_LARGE, prv->leb128.offset, event);
    }
    prv->header.dimensions.y = value;
    prv->state = DOTS_DETAIL_STATE_FRAME_RATE;
    break;
  case DOTS_DETAIL_STATE_FRAME_RATE:
    prv->header.frame_rate = value;
    prv->state = DOTS_DETAIL_STATE_FRAME;
    event->type = DOTS_EVENT_HEADER;
    event->offset = 0;
    event->header = prv->header;
    break;
  case DOTS_DETAIL_STATE_X:
    if (value >= prv->header.dimensions.x) {
      return dots_detail_fail(prv, DOTS_OUTSIDE_GRID, prv->leb128.offset,
                              event);
    }
    prv->run.head.x = value;
    prv->run.cells_left = prv->header.dimensions.x - value;
    prv->state = DOTS_DETAIL_STATE_Y;
    break;
  case DOTS_DETAIL_STATE_Y:
    if (value >= prv->header.dimensions.y) {
      return dots_detail_fail(prv, DOTS_OUTSIDE_GRID, prv->leb128.offset,
                              event);
    }
    prv->run.head.y = value;
    prv->state = DOTS_DETAIL_STATE_COUNT;
    break;
  case DOTS_DETAIL_STATE_COUNT:
    prv->run.head.count = value;
    prv->run.data_left = value;
    prv->state = value == 0 ? DOTS_DETAIL_STATE_BLOCKS : DOTS_DETAIL_STATE_DATA;
    event->type = DOTS_EVENT_RUN;
    event->offset = prv->run.offset;
    event->run = prv->run.head;
    break;
  case DOTS_DETAIL_STATE_FOURCC:
  case DOTS_DETAIL_STATE_FRAME:
  case DOTS_DETAIL_STATE_BLOCKS:
  case DOTS_DETAIL_STATE_DATA:
  case DOTS_DETAIL_STATE_END:
  case DOTS_DETAIL_STATE_ERROR:
    break; /* not reached: no field */
  }
  return 1;
}

/**
 * Reads the start of a frame, or end-of-stream. A token other than a
 * clear is left to the runs of the frame.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_read_frame(struct dots_detail_reader_prv *prv,
                                     unsigned char octet,
                                     struct dots_event *event) {
  if (octet == DOTS_DETAIL_END_OF_STREAM) {
    return dots_detail_token(prv, DOTS_EVENT_END_OF_STREAM,
                             DOTS_DETAIL_STATE_END, event);
  }
  if (octet == DOTS_DETAIL_CLEAR) {
    event->clear = true;
    return dots_detail_token(prv, DOTS_EVENT_FRAME, DOTS_DETAIL_STATE_BLOCKS,
                             event);
  }
  if (octet != DOTS_DETAIL_START_OF_RUN && octet != DOTS_DETAIL_END_OF_BLOCKS) {
    return dots_detail_fail(prv, DOTS_MALFORMED, prv->offset, event);
  }
  event->type = DOTS_EVENT_FRAME;
  event->offset = prv->offset;
  prv->state = DOTS_DETAIL_STATE_BLOCKS;
  return 0;
}

/**
 * Reads the start of a run, or end-of-blocks.
 *
 * @param prv the reader's state
 * @param octet the next octet of the input
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_read_runs(struct dots_detail_reader_prv *prv,
                                    unsigned char octet,
                                    struct dots_event *event) {
  if (octet == DOTS_DETAIL_START_OF_RUN) {
    prv->run.offset = prv->offset;
    prv->state = DOTS_DETAIL_STATE_X;
    ++prv->offset;
    return 1;
  }
  if (octet == DOTS_DETAIL_END_OF_BLOCKS) {
    return dots_detail_token(prv, DOTS_EVENT_END_OF_BLOCKS,
                             DOTS_DETAIL_STATE_FRAME, event);
  }
  return dots_detail_fail(prv, DOTS_MALFORMED, prv->offset, event);
}

/**
 * Reads blocks of the current run, as much as the input and the row
 * hold (RUN-1, DEC-1, DEC-3).
 *
 * @param prv the reader's state
 * @param data the rest of the input
 * @param size the number of octets at data, at least 1
 * @param[out] event the event, if any
 * @return the number of octets used: at least 1, or 0 with an event
 */
static size_t dots_detail_read_blocks(struct dots_detail_reader_prv *prv,
                                      const unsigned char *data, size_t size,
                                      struct dots_event *event) {
  uint64_t limit = prv->run.data_left < prv->run.cells_left
                       ? prv->run.data_left
                       : prv->run.cells_left;
  size_t used = limit < size ? (size_t)limit : size;

  if (limit == 0) {
    return dots_detail_fail(prv, DOTS_OUTSIDE_GRID, prv->offset, event);
  }
  event->type = DOTS_EVENT_CHUNK;
  event->offset = prv->offset;
  event->chunk.octets = data;
  event->chunk.size = used;
  prv->run.data_left -= used;
  prv->run.cells_left -= used;
  prv->offset += used;
  prv->state = prv->run.data_left == 0 ? DOTS_DETAIL_STATE_BLOCKS
                                       : DOTS_DETAIL_STATE_DATA;
  return used;
}

void dots_reader_init(struct dots_reader *reader) {
  static const struct dots_reader initial = DOTS_DETAIL_ZERO;

  *reader = initial;
}

size_t dots_reader_feed(struct dots_reader *reader, const unsigned char *data,
                        size_t size, struct dots_event *event) {
  static const struct dots_event none = DOTS_DETAIL_ZERO;
  struct dots_detail_reader_prv *prv = &reader->prv;
  size_t used = 0;

  if (prv->state == DOTS_DETAIL_STATE_ERROR) {
    *event = prv->error;
    return 0;
  }
  *event = none;
  if (prv->state == DOTS_DETAIL_STATE_END) {
    return size; /* STR-2 */
  }
  while (used < size && event->type == DOTS_EVENT_NONE) {
    unsigned char octet = data[used];

    switch (prv->state) {
    case DOTS_DETAIL_STATE_FOURCC:
      used += dots_detail_read_fourcc(prv, octet, event);
      break;
    case DOTS_DETAIL_STATE_MAJOR:
    case DOTS_DETAIL_STATE_MINOR:
    case DOTS_DETAIL_STATE_UPDATE:
    case DOTS_DETAIL_STATE_COLUMNS:
    case DOTS_DETAIL_STATE_ROWS:
    case DOTS_DETAIL_STATE_FRAME_RATE:
    case DOTS_DETAIL_STATE_X:
    case DOTS_DETAIL_STATE_Y:
    case DOTS_DETAIL_STATE_COUNT:
      used += dots_detail_read_field(prv, octet, event);
      break;
    case DOTS_DETAIL_STATE_FRAME:
      used += dots_detail_read_frame(prv, octet, event);
      break;
    case DOTS_DETAIL_STATE_BLOCKS:
      used += dots_detail_read_runs(prv, octet, event);
      break;
    case DOTS_DETAIL_STATE_DATA:
      used += dots_detail_read_blocks(prv, data + used, size - used, event);
      break;
    case DOTS_DETAIL_STATE_END:
    case DOTS_DETAIL_STATE_ERROR:
      break; /* not reached: an event ends the loop */
    }
  }
  return used;
}

void dots_reader_finish(struct dots_reader *reader, struct dots_event *event) {
  static const struct dots_event none = DOTS_DETAIL_ZERO;
  struct dots_detail_reader_prv *prv = &reader->prv;

  if (prv->state == DOTS_DETAIL_STATE_ERROR) {
    *event = prv->error;
    return;
  }
  *event = none;
  if (prv->state == DOTS_DETAIL_STATE_END) {
    event->type = DOTS_EVENT_END_OF_STREAM;
    event->offset = prv->offset - 1; /* the end-of-stream token */
    return;
  }
  event->type = DOTS_EVENT_ERROR;
  event->code = DOTS_TRUNCATED;
  event->offset = prv->offset;
}

#endif /* DOTS_READER_INC */
