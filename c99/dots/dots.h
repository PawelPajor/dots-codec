/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file dots.h
 * Reader and writer of DOTS streams, in C99.
 *
 * Include this header wherever it is needed. In exactly one source
 * file, define DOTS_IMPLEMENTATION before including it. Both parts
 * compile as C++11 and later too.
 *
 * The interface reads and writes a stream event by event and allocates
 * nothing. Its names start with `dots_`; macros and constants, in
 * capitals, with `DOTS_`.
 *
 * Names of the implementation start with `dots_detail_`, and in
 * capitals likewise. They are not part of the interface, and may change
 * at any time.
 *
 * The private state of a struct `dots_x` is its member `prv`, of
 * type `struct dots_detail_x_prv`.
 */

/**
 * @mainpage DOTS in C99
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DOTS" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DOTS](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dots.h: no dependencies. See dots.h for how to include it.
 *
 * It reads and writes a stream @ref events "event by event" and
 * allocates nothing: a @ref reader "reader", a @ref writer "writer",
 * and a @ref composer "composer" that keeps the state of the grid.
 *
 * Examples:
 *
 * - @ref event_read.c reads a stream and prints each frame.
 * - @ref event_write.c writes a stream of three frames.
 */
/**
 * @example event_read.c
 * Reads a stream and prints each frame.
 */
/**
 * @example event_write.c
 * Writes a stream of three frames.
 */

#ifndef DOTS_H
#define DOTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The major version a stream carries (HDR-1). */
#define DOTS_SPEC_MAJOR 0

/** The minor version a stream carries (HDR-1). */
#define DOTS_SPEC_MINOR 3

/** Result codes, with the values of the specification. */
enum dots_code {
  DOTS_OK = 0,
  DOTS_UNSUPPORTED_VERSION = 1,
  DOTS_INVALID_VALUE = 2,
  DOTS_OUTSIDE_GRID = 3,
  DOTS_TRUNCATED = 4,
  DOTS_MALFORMED = 5,
  DOTS_TOO_LARGE = 6
};

/**
 * The name of a code, as the specification writes it.
 *
 * @param code a code
 * @return its name, or NULL if the code is unknown
 */
const char *dots_code_name(enum dots_code code);

/**
 * @defgroup events Events
 *
 * The parts of a stream, in stream order: what the reader gives and
 * the writer takes.
 *
 * @{
 */

/** The type of an event. */
enum dots_event_type {
  /** no event */
  DOTS_EVENT_NONE,
  /** the header: event.header */
  DOTS_EVENT_HEADER,
  /** the start of a frame: event.clear */
  DOTS_EVENT_FRAME,
  /** the start of a run: event.run */
  DOTS_EVENT_RUN,
  /** octets of the current run: event.chunk */
  DOTS_EVENT_CHUNK,
  /** the end of the frame */
  DOTS_EVENT_END_OF_BLOCKS,
  /** the end of the stream */
  DOTS_EVENT_END_OF_STREAM,
  /** an error: event.code */
  DOTS_EVENT_ERROR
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
  struct dots_coordinates dimensions; /**< columns, rows */
  uint64_t frame_rate;
};

/** The start of a run. */
struct dots_run {
  uint64_t x;
  uint64_t y;
  uint64_t count;
};

/** A piece of the data of the current run. */
struct dots_chunk {
  const unsigned char *octets;
  size_t size;
};

/** An event. Its type says which members hold it. */
struct dots_event {
  enum dots_event_type type;
  uint64_t offset; /**< the offset of the event, or of the error */
  enum dots_code code;
  bool clear; /**< the frame starts with a clear */
  struct dots_header header;
  struct dots_run run;
  struct dots_chunk chunk;
};

/** @} */

/**
 * @defgroup composer Composer
 *
 * Applies the events of a reader to the state of the grid (CMP-1 and
 * CMP-2), in blocks the caller provides. The composer allocates
 * nothing. dots_braille can show a block.
 *
 * @code
 * struct dots_composer composer;
 *
 * on DOTS_EVENT_HEADER:
 *   if (!dots_composer_init(&composer, &event.header, blocks, count)) {
 *     ... the grid has more cells than count ...
 *   }
 * on any other event:
 *   dots_composer_apply(&composer, &event);
 * on DOTS_EVENT_END_OF_BLOCKS:
 *   ... blocks hold the state left by the frame ...
 * @endcode
 *
 * @{
 */

/** The state of a composer: private, it may change at any time. */
struct dots_detail_composer_prv {
  unsigned char *blocks;
  size_t columns;
  size_t rows;
  size_t next; /**< the index of the next cell of the run */
};

/** A composer. */
struct dots_composer {
  struct dots_detail_composer_prv prv; /**< private */
};

/**
 * Starts composing a stream, from the initial state.
 *
 * @param composer the composer
 * @param header the header of the stream, as a reader read it
 * @param blocks the state: the block of cell (x, y) is at index
 *        y * columns + x
 * @param count the number of blocks at blocks
 * @return true, or false if count is less than columns * rows
 */
bool dots_composer_init(struct dots_composer *composer,
                        const struct dots_header *header, unsigned char *blocks,
                        size_t count);

/**
 * Applies an event of the reader that read the header given to
 * dots_composer_init. A frame with a clear and a chunk change the
 * state, a run says where its chunks go, other events do nothing.
 *
 * @param composer the composer
 * @param event the event
 */
void dots_composer_apply(struct dots_composer *composer,
                         const struct dots_event *event);

/**
 * The Braille pattern of a block (Section 5 of dots/content.md).
 *
 * @param block a block
 * @return its code point, from U+2800 to U+28FF
 */
uint32_t dots_braille(unsigned char block);

/** @} */

/** A leb128, read one octet at a time. */
struct dots_detail_leb128_reader {
  uint64_t value;  /**< its value, so far */
  uint64_t offset; /**< its offset */
  unsigned shift;  /**< the shift of its next octet; 0 before its first */
  bool too_large;  /**< its value is above MAX_VALUE */
};

/** What an octet does to a leb128. */
enum dots_detail_leb128_reader_result {
  /** the leb128 continues */
  DOTS_DETAIL_LEB128_READER_MORE,

  /** the leb128 ends: its value is in value */
  DOTS_DETAIL_LEB128_READER_DONE,

  /** the octet is a 0x00 tail */
  DOTS_DETAIL_LEB128_READER_MALFORMED,

  /** the leb128 ends, above MAX_VALUE */
  DOTS_DETAIL_LEB128_READER_TOO_LARGE
};

/**
 * @defgroup reader Reader
 *
 * An incremental (push) parser. The caller feeds the stream in chunks
 * of any size, in order, and receives one event per call. The reader
 * allocates nothing and never holds the stream.
 *
 * @code
 * struct dots_reader reader;
 * struct dots_event event;
 *
 * dots_reader_init(&reader);
 * while (size > 0) {
 *   size_t used = dots_reader_feed(&reader, data, size, &event);
 *
 *   data += used;
 *   size -= used;
 *   ... handle event, stop on END_OF_STREAM or ERROR ...
 * }
 * dots_reader_finish(&reader, &event);   at the end of input
 * @endcode
 *
 * @{
 */

/** The states of a reader: the part of the stream it reads next. */
enum dots_detail_state {
  DOTS_DETAIL_STATE_FOURCC,
  DOTS_DETAIL_STATE_MAJOR,
  DOTS_DETAIL_STATE_MINOR,
  DOTS_DETAIL_STATE_UPDATE,
  DOTS_DETAIL_STATE_COLUMNS,
  DOTS_DETAIL_STATE_ROWS,
  DOTS_DETAIL_STATE_FRAME_RATE,

  /** a frame, or end-of-stream */
  DOTS_DETAIL_STATE_FRAME,

  /** a run, or end-of-blocks */
  DOTS_DETAIL_STATE_BLOCKS,

  DOTS_DETAIL_STATE_X,
  DOTS_DETAIL_STATE_Y,
  DOTS_DETAIL_STATE_COUNT,
  DOTS_DETAIL_STATE_DATA,

  /** nothing: the stream has ended */
  DOTS_DETAIL_STATE_END,

  DOTS_DETAIL_STATE_ERROR
};

/** The run being read. */
struct dots_detail_run {
  struct dots_run head; /**< its position and count */
  uint64_t offset;      /**< its offset */
  uint64_t data_left;   /**< its data octets not yet read */
  uint64_t cells_left;  /**< the cells left in its row */
};

/** The state of a reader: private, it may change at any time. */
struct dots_detail_reader_prv {
  enum dots_detail_state state;
  uint64_t offset;
  struct dots_header header;
  struct dots_detail_run run;
  struct dots_detail_leb128_reader leb128;
  struct dots_event error;
};

/** A reader. */
struct dots_reader {
  struct dots_detail_reader_prv prv; /**< private */
};

/**
 * Starts reading a stream.
 *
 * @param reader the reader
 */
void dots_reader_init(struct dots_reader *reader);

/**
 * Reads the input up to the next event. DOTS_EVENT_NONE means all
 * input is used and more is needed. A chunk points into the input, and
 * is valid until the next call. After
 * DOTS_EVENT_END_OF_STREAM, which means the stream is well-formed, it
 * uses all input and ignores it (STR-2). After DOTS_EVENT_ERROR it uses
 * nothing and gives the same error.
 *
 * @param reader the reader
 * @param data the next octets of the stream
 * @param size the number of octets at data
 * @param[out] event the event
 * @return the number of octets used
 */
size_t dots_reader_feed(struct dots_reader *reader, const unsigned char *data,
                        size_t size, struct dots_event *event);

/**
 * Ends the input. Gives DOTS_EVENT_END_OF_STREAM if the stream ended,
 * otherwise the error: TRUNCATED at the end of the stream, or the error
 * already found.
 *
 * @param reader the reader
 * @param[out] event the event
 */
void dots_reader_finish(struct dots_reader *reader, struct dots_event *event);

/** @} */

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
 * struct dots_writer writer;
 * struct dots_writer_result result;
 *
 * dots_writer_init(&writer);
 * for each event, up to END_OF_STREAM:
 *   result = dots_writer_put(&writer, &event, out, sizeof out);
 *   ... on DOTS_WRITER_OK, the next result.size octets of the stream
 *       are at result.octets ...
 * @endcode
 *
 * @{
 */

/** The most octets an event other than a chunk is written as. */
#define DOTS_WRITER_MAX 64

/** What the writer did with an event. */
enum dots_writer_status {
  /** the event is written */
  DOTS_WRITER_OK,
  /** it breaks a stream requirement: code */
  DOTS_WRITER_ILL_FORMED,
  /** the stream has no such event next */
  DOTS_WRITER_OUT_OF_ORDER,
  /** a chunk past the count of its run */
  DOTS_WRITER_PAST_COUNT,
  /** an event but a chunk whose octets do not fit the capacity */
  DOTS_WRITER_NO_SPACE
};

/** The result of a call of the writer. */
struct dots_writer_result {
  enum dots_writer_status status;
  enum dots_code code; /**< the code of the requirement, if ILL_FORMED */
  /** the event's octets: in out, or a chunk's own; NULL if refused */
  const unsigned char *octets;
  size_t size; /**< the number of octets at octets */
};

/** The state of a writer: private, it may change at any time. */
struct dots_detail_writer_prv {
  struct dots_reader reader; /**< has read every octet written */
  bool frame; /**< a frame without a clear has started, none of it written */
};

/** A writer. */
struct dots_writer {
  struct dots_detail_writer_prv prv; /**< private */
};

/**
 * Starts writing a stream.
 *
 * @param writer the writer
 */
void dots_writer_init(struct dots_writer *writer);

/**
 * Writes an event. A frame without a clear is written as nothing: its
 * first octet belongs to its runs. A run whose blocks go past the row
 * is refused. The offset, and the members the type of the event does
 * not name, are ignored.
 *
 * @param writer the writer
 * @param event the event
 * @param[out] out where the octets of any event but a chunk go
 * @param capacity the number of octets out holds: DOTS_WRITER_MAX is
 *        enough for any event; a chunk uses none
 * @return DOTS_WRITER_OK and where the event's octets are, or a
 *         refusal
 */
struct dots_writer_result dots_writer_put(struct dots_writer *writer,
                                          const struct dots_event *event,
                                          unsigned char *out, size_t capacity);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* DOTS_H */

#if defined(DOTS_IMPLEMENTATION) && !defined(DOTS_IMPLEMENTATION_DONE)
#define DOTS_IMPLEMENTATION_DONE

/** An initializer of a struct with all members zero, in C and C++. */
#ifdef __cplusplus
#define DOTS_DETAIL_ZERO                                                       \
  {                                                                            \
  }
#else
#define DOTS_DETAIL_ZERO {0}
#endif

const char *dots_code_name(enum dots_code code) {
  switch (code) {
  case DOTS_OK:
    return "OK";
  case DOTS_UNSUPPORTED_VERSION:
    return "UNSUPPORTED_VERSION";
  case DOTS_INVALID_VALUE:
    return "INVALID_VALUE";
  case DOTS_OUTSIDE_GRID:
    return "OUTSIDE_GRID";
  case DOTS_TRUNCATED:
    return "TRUNCATED";
  case DOTS_MALFORMED:
    return "MALFORMED";
  case DOTS_TOO_LARGE:
    return "TOO_LARGE";
  }
  return NULL;
}

/**
 * Gives every cell the initial state: the block 0x00.
 *
 * @param prv the composer's state
 */
static void dots_detail_clear(struct dots_detail_composer_prv *prv) {
  size_t i;

  for (i = 0; i < prv->columns * prv->rows; ++i) {
    prv->blocks[i] = 0x00;
  }
}

/**
 * Sets the blocks of a chunk (CMP-2).
 *
 * @param prv the composer's state
 * @param chunk the chunk
 */
static void dots_detail_compose_blocks(struct dots_detail_composer_prv *prv,
                                       const struct dots_chunk *chunk) {
  size_t i;

  for (i = 0; i < chunk->size && prv->next < prv->columns * prv->rows; ++i) {
    prv->blocks[prv->next] = chunk->octets[i];
    ++prv->next;
  }
}

bool dots_composer_init(struct dots_composer *composer,
                        const struct dots_header *header, unsigned char *blocks,
                        size_t count) {
  struct dots_detail_composer_prv *prv = &composer->prv;

  if (header->dimensions.x * header->dimensions.y > count) {
    return false;
  }
  prv->blocks = blocks;
  prv->columns = (size_t)header->dimensions.x;
  prv->rows = (size_t)header->dimensions.y;
  prv->next = 0;
  dots_detail_clear(prv);
  return true;
}

void dots_composer_apply(struct dots_composer *composer,
                         const struct dots_event *event) {
  struct dots_detail_composer_prv *prv = &composer->prv;

  switch (event->type) {
  case DOTS_EVENT_FRAME:
    if (event->clear) {
      dots_detail_clear(prv);
    }
    break;
  case DOTS_EVENT_RUN:
    if (event->run.x < prv->columns && event->run.y < prv->rows) {
      prv->next = (size_t)event->run.y * prv->columns + (size_t)event->run.x;
    } else {
      prv->next = prv->columns * prv->rows; /* nothing to set */
    }
    break;
  case DOTS_EVENT_CHUNK:
    dots_detail_compose_blocks(prv, &event->chunk);
    break;
  case DOTS_EVENT_NONE:
  case DOTS_EVENT_HEADER:
  case DOTS_EVENT_END_OF_BLOCKS:
  case DOTS_EVENT_END_OF_STREAM:
  case DOTS_EVENT_ERROR:
    break;
  }
}

uint32_t dots_braille(unsigned char block) {
  static const unsigned char values[8] = {0x01, 0x08, 0x02, 0x10,
                                          0x04, 0x20, 0x40, 0x80};
  uint32_t pattern = 0x2800;
  unsigned n;

  for (n = 0; n < 8; ++n) {
    if (block & 1u << n) {
      pattern += values[n];
    }
  }
  return pattern;
}

/**
 * Adds one octet to a leb128 (INT-1). A value above MAX_VALUE is known
 * only at the last octet: before it, a 0x00 tail or the end of the
 * stream makes the octets no leb128 at all.
 *
 * @param leb128 the leb128
 * @param octet the octet
 * @param offset the offset of the octet
 * @return what the octet does to the leb128
 */
static enum dots_detail_leb128_reader_result
dots_detail_leb128_read(struct dots_detail_leb128_reader *leb128,
                        unsigned char octet, uint64_t offset) {
  uint64_t bits = octet & 0x7F;
  enum dots_detail_leb128_reader_result result;

  if (leb128->shift == 0) {
    leb128->offset = offset;
    leb128->value = 0;
    leb128->too_large = false;
  }
  if (leb128->shift < 64) {
    if (leb128->shift == 63 && bits > 1) {
      leb128->too_large = true;
    }
    leb128->value |= bits << leb128->shift;
  } else if (bits != 0) {
    leb128->too_large = true;
  }
  if (octet & 0x80) {
    if (leb128->shift < 64) {
      leb128->shift += 7;
    }
    return DOTS_DETAIL_LEB128_READER_MORE;
  }
  if (octet == 0 && leb128->shift != 0) {
    return DOTS_DETAIL_LEB128_READER_MALFORMED;
  }
  result = leb128->too_large ? DOTS_DETAIL_LEB128_READER_TOO_LARGE
                             : DOTS_DETAIL_LEB128_READER_DONE;
  leb128->shift = 0;
  return result;
}

/**
 * Writes a leb128 (INT-1), with no 0x00 tail.
 *
 * @param value its value
 * @param[out] out where its octets go: room for 10
 * @return the number of octets written, 1 to 10
 */
static size_t dots_detail_leb128_write(uint64_t value, unsigned char *out) {
  size_t size = 0;

  while (value > 0x7F) {
    out[size] = (unsigned char)((value & 0x7F) | 0x80);
    ++size;
    value >>= 7;
  }
  out[size] = (unsigned char)value;
  return size + 1;
}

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

/**
 * Encodes an event other than a chunk.
 *
 * @param event the event
 * @param[out] out where its octets go: room for DOTS_WRITER_MAX
 * @return the number of octets
 */
static size_t dots_detail_encode(const struct dots_event *event,
                                 unsigned char *out) {
  size_t size = 0;
  size_t i;

  switch (event->type) {
  case DOTS_EVENT_HEADER:
    for (i = 0; i < sizeof dots_detail_fourcc; ++i) {
      out[i] = dots_detail_fourcc[i];
    }
    size = sizeof dots_detail_fourcc;
    size += dots_detail_leb128_write(event->header.version.major, out + size);
    size += dots_detail_leb128_write(event->header.version.minor, out + size);
    size += dots_detail_leb128_write(event->header.version.update, out + size);
    size += dots_detail_leb128_write(event->header.dimensions.x, out + size);
    size += dots_detail_leb128_write(event->header.dimensions.y, out + size);
    size += dots_detail_leb128_write(event->header.frame_rate, out + size);
    break;
  case DOTS_EVENT_FRAME:
    if (event->clear) {
      out[0] = DOTS_DETAIL_CLEAR;
      size = 1;
    }
    break;
  case DOTS_EVENT_RUN:
    out[0] = DOTS_DETAIL_START_OF_RUN;
    size = 1;
    size += dots_detail_leb128_write(event->run.x, out + size);
    size += dots_detail_leb128_write(event->run.y, out + size);
    size += dots_detail_leb128_write(event->run.count, out + size);
    break;
  case DOTS_EVENT_END_OF_BLOCKS:
    out[0] = DOTS_DETAIL_END_OF_BLOCKS;
    size = 1;
    break;
  case DOTS_EVENT_END_OF_STREAM:
    out[0] = DOTS_DETAIL_END_OF_STREAM;
    size = 1;
    break;
  case DOTS_EVENT_NONE:
  case DOTS_EVENT_CHUNK:
  case DOTS_EVENT_ERROR:
    break; /* not reached: no such event is encoded */
  }
  return size;
}

/**
 * Whether the stream written so far may go on with an event of the
 * type of the event.
 *
 * @param prv the writer's state
 * @param event the event
 * @return whether it may
 */
static bool dots_detail_writer_allows(const struct dots_detail_writer_prv *prv,
                                      const struct dots_event *event) {
  enum dots_detail_state state =
      prv->frame ? DOTS_DETAIL_STATE_BLOCKS : prv->reader.prv.state;

  switch (event->type) {
  case DOTS_EVENT_HEADER:
    return state == DOTS_DETAIL_STATE_FOURCC;
  case DOTS_EVENT_FRAME:
  case DOTS_EVENT_END_OF_STREAM:
    return state == DOTS_DETAIL_STATE_FRAME;
  case DOTS_EVENT_RUN:
  case DOTS_EVENT_END_OF_BLOCKS:
    return state == DOTS_DETAIL_STATE_BLOCKS;
  case DOTS_EVENT_CHUNK:
    return state == DOTS_DETAIL_STATE_DATA;
  case DOTS_EVENT_NONE:
  case DOTS_EVENT_ERROR:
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
static enum dots_code dots_detail_check(struct dots_reader *reader,
                                        const unsigned char *octets,
                                        size_t size) {
  struct dots_event event;
  size_t used = 0;

  while (used < size) {
    used += dots_reader_feed(reader, octets + used, size - used, &event);
    if (event.type == DOTS_EVENT_ERROR) {
      return event.code;
    }
  }
  return DOTS_OK;
}

/**
 * Whether the current run can still end well-formed: its data left
 * fits the cells left in its row (DEC-3).
 *
 * @param prv the reader's state
 * @return DOTS_OK, or the code of the requirement no data can satisfy
 */
static enum dots_code
dots_detail_completable(const struct dots_detail_reader_prv *prv) {
  if (prv->state != DOTS_DETAIL_STATE_DATA) {
    return DOTS_OK; /* no run, or it has ended */
  }
  return prv->run.data_left <= prv->run.cells_left ? DOTS_OK
                                                   : DOTS_OUTSIDE_GRID;
}

void dots_writer_init(struct dots_writer *writer) {
  static const struct dots_writer initial = DOTS_DETAIL_ZERO;

  *writer = initial;
}

struct dots_writer_result dots_writer_put(struct dots_writer *writer,
                                          const struct dots_event *event,
                                          unsigned char *out, size_t capacity) {
  static const struct dots_writer_result none = DOTS_DETAIL_ZERO;
  struct dots_detail_writer_prv *prv = &writer->prv;
  struct dots_writer_result result = none;
  unsigned char encoded[DOTS_WRITER_MAX];
  const unsigned char *octets = encoded;
  struct dots_reader reader;
  bool chunk = event->type == DOTS_EVENT_CHUNK;
  size_t size;
  size_t i;

  if (!dots_detail_writer_allows(prv, event)) {
    result.status = DOTS_WRITER_OUT_OF_ORDER;
    return result;
  }
  if (chunk) {
    if (event->chunk.size > prv->reader.prv.run.data_left) {
      result.status = DOTS_WRITER_PAST_COUNT;
      return result;
    }
    octets = event->chunk.octets;
    size = event->chunk.size;
  } else {
    size = dots_detail_encode(event, encoded);
  }
  if (!chunk && size > capacity) {
    result.status = DOTS_WRITER_NO_SPACE;
    return result;
  }
  reader = prv->reader;
  result.code = dots_detail_check(&reader, octets, size);
  if (result.code == DOTS_OK) {
    result.code = dots_detail_completable(&reader.prv);
  }
  if (result.code != DOTS_OK) {
    result.status = DOTS_WRITER_ILL_FORMED;
    return result;
  }
  prv->reader = reader;
  prv->frame = event->type == DOTS_EVENT_FRAME && !event->clear;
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

#endif /* DOTS_IMPLEMENTATION */
