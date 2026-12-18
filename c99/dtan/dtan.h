/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file dtan.h
 * Reader and writer of DTAN streams, in C99.
 *
 * Include this header wherever it is needed. In exactly one source
 * file, define DTAN_IMPLEMENTATION before including it. Both parts
 * compile as C++11 and later too.
 *
 * The interface reads and writes a stream event by event and allocates
 * nothing. Names of the event interface start with `dtan_evt_`, others
 * with `dtan_`. Macros and constants are in capitals: `DTAN_EVT_`,
 * `DTAN_`.
 *
 * Names of the implementation start with `dtan_detail_evt_` or
 * `dtan_detail_`, and in capitals likewise.
 * They are not part of the interface, and may change at any time.
 *
 * The private state of a struct `dtan_evt_x` is its member `prv`, of
 * type `struct dtan_detail_evt_x_prv`.
 */

/**
 * @mainpage DTAN in C99
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DTAN" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DTAN](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dtan.h: no dependencies. See dtan.h for how to include it.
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

#ifndef DTAN_H
#define DTAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The major version a stream carries (HDR-1). */
#define DTAN_SPEC_MAJOR 0

/** The minor version a stream carries (HDR-1). */
#define DTAN_SPEC_MINOR 3

/** Result codes, with the values of the specification. */
enum dtan_code {
  DTAN_OK = 0,
  DTAN_UNSUPPORTED_VERSION = 1,
  DTAN_INVALID_VALUE = 2,
  DTAN_OUTSIDE_GRID = 3,
  DTAN_TRUNCATED = 4,
  DTAN_MALFORMED = 5,
  DTAN_TOO_LARGE = 6,
  DTAN_INVALID_TEXT = 7
};

/**
 * The name of a code, as the specification writes it.
 *
 * @param code a code
 * @return its name, or NULL if the code is unknown
 */
const char *dtan_code_name(enum dtan_code code);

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

/**
 * @defgroup composer Composer
 *
 * Applies the events of a reader to the state of the grid (CMP-1 to
 * CMP-3), in cells the caller provides. The composer allocates
 * nothing. The surface of a cell is its character if it has one,
 * otherwise its block, which dtan_braille can show.
 *
 * @code
 * struct dtan_evt_composer composer;
 *
 * on DTAN_EVT_EVENT_HEADER:
 *   if (!dtan_evt_composer_init(&composer, &event.header, cells, count)) {
 *     ... the grid has more cells than count ...
 *   }
 * on any other event:
 *   dtan_evt_composer_apply(&composer, &event);
 * on DTAN_EVT_EVENT_END_OF_TEXT:
 *   ... cells hold the state left by the frame ...
 * @endcode
 *
 * @{
 */

/** A cell of the state: cell (x, y) is at index y * columns + x. */
struct dtan_cell {
  uint32_t character; /**< its character, or 0 if it has none */
  unsigned char block;
};

/** The state of a composer: private, it may change at any time. */
struct dtan_detail_evt_composer_prv {
  struct dtan_cell *cells;
  size_t columns;
  size_t rows;
  size_t next; /**< the index of the next cell of the run */
  bool text;   /**< the run is in the text layer */
};

/** A composer. */
struct dtan_evt_composer {
  struct dtan_detail_evt_composer_prv prv; /**< private */
};

/**
 * Starts composing a stream, from the initial state.
 *
 * @param composer the composer
 * @param header the header of the stream, as a reader read it
 * @param cells the cells of the state
 * @param count the number of cells at cells
 * @return true, or false if count is less than columns * rows
 */
bool dtan_evt_composer_init(struct dtan_evt_composer *composer,
                            const struct dtan_header *header,
                            struct dtan_cell *cells, size_t count);

/**
 * Applies an event of the reader that read the header given to
 * dtan_evt_composer_init. A frame with a clear and a chunk change the
 * state, a run says where its chunks go, other events do nothing.
 *
 * @param composer the composer
 * @param event the event
 */
void dtan_evt_composer_apply(struct dtan_evt_composer *composer,
                             const struct dtan_evt_event *event);

/**
 * The Braille pattern of a block (Section 5 of dtan/content.md).
 *
 * @param block a block
 * @return its code point, from U+2800 to U+28FF
 */
uint32_t dtan_braille(unsigned char block);

/** @} */

/** A leb128, read one octet at a time. */
struct dtan_detail_evt_leb128_reader {
  uint64_t value;  /**< its value, so far */
  uint64_t offset; /**< its offset */
  unsigned shift;  /**< the shift of its next octet; 0 before its first */
  bool too_large;  /**< its value is above MAX_VALUE */
};

/** What an octet does to a leb128. */
enum dtan_detail_evt_leb128_reader_result {
  /** the leb128 continues */
  DTAN_DETAIL_EVT_LEB128_READER_MORE,

  /** the leb128 ends: its value is in value */
  DTAN_DETAIL_EVT_LEB128_READER_DONE,

  /** the octet is a 0x00 tail */
  DTAN_DETAIL_EVT_LEB128_READER_MALFORMED,

  /** the leb128 ends, above MAX_VALUE */
  DTAN_DETAIL_EVT_LEB128_READER_TOO_LARGE
};

/** The most octets of a UTF-8 sequence (Section 3 of RFC 3629). */
#define DTAN_DETAIL_UTF8_MAX 4

/**
 * A UTF-8 sequence, read one octet at a time. It is in progress while
 * size < length, and complete when size == length.
 */
struct dtan_detail_evt_utf8 {
  unsigned char octets[DTAN_DETAIL_UTF8_MAX]; /**< its octets read */
  unsigned size;                              /**< their number */
  unsigned length; /**< its length, set by its first octet */
  uint64_t offset; /**< its offset */
};

/** What an octet does to a UTF-8 sequence. */
enum dtan_detail_evt_utf8_result {
  /** the sequence continues */
  DTAN_DETAIL_EVT_UTF8_MORE,
  /** the sequence ends: it is in octets */
  DTAN_DETAIL_EVT_UTF8_DONE,
  /** the sequence is ill-formed */
  DTAN_DETAIL_EVT_UTF8_INVALID
};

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
 * struct dtan_evt_writer writer;
 * struct dtan_evt_writer_result result;
 *
 * dtan_evt_writer_init(&writer);
 * for each event, up to END_OF_STREAM:
 *   result = dtan_evt_writer_put(&writer, &event, out, sizeof out);
 *   ... on DTAN_EVT_WRITER_OK, the next result.size octets of the stream
 *       are at result.octets ...
 * @endcode
 *
 * @{
 */

/** The most octets an event other than a chunk is written as. */
#define DTAN_EVT_WRITER_MAX 74

/** What the writer did with an event. */
enum dtan_evt_writer_status {
  /** the event is written */
  DTAN_EVT_WRITER_OK,
  /** it breaks a stream requirement: code */
  DTAN_EVT_WRITER_ILL_FORMED,
  /** the stream has no such event next */
  DTAN_EVT_WRITER_OUT_OF_ORDER,
  /** a chunk past the count of its run */
  DTAN_EVT_WRITER_PAST_COUNT,
  /** an event but a chunk whose octets do not fit the capacity */
  DTAN_EVT_WRITER_NO_SPACE
};

/** The result of a call of the writer. */
struct dtan_evt_writer_result {
  enum dtan_evt_writer_status status;
  enum dtan_code code; /**< the code of the requirement, if ILL_FORMED */
  /** the event's octets: in out, or a chunk's own; NULL if refused */
  const unsigned char *octets;
  size_t size; /**< the number of octets at octets */
};

/** The state of a writer: private, it may change at any time. */
struct dtan_detail_evt_writer_prv {
  struct dtan_evt_reader reader; /**< has read every octet written */
  bool frame; /**< a frame without a clear has started, none of it written */
};

/** A writer. */
struct dtan_evt_writer {
  struct dtan_detail_evt_writer_prv prv; /**< private */
};

/**
 * Starts writing a stream.
 *
 * @param writer the writer
 */
void dtan_evt_writer_init(struct dtan_evt_writer *writer);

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
 * @param capacity the number of octets out holds: DTAN_EVT_WRITER_MAX is
 *        enough for any event; a chunk uses none
 * @return DTAN_EVT_WRITER_OK and where the event's octets are, or a
 *         refusal
 */
struct dtan_evt_writer_result
dtan_evt_writer_put(struct dtan_evt_writer *writer,
                    const struct dtan_evt_event *event, unsigned char *out,
                    size_t capacity);

/** @} */

#ifdef __cplusplus
}
#endif

#endif /* DTAN_H */

#if defined(DTAN_IMPLEMENTATION) && !defined(DTAN_IMPLEMENTATION_DONE)
#define DTAN_IMPLEMENTATION_DONE

/** An initializer of a struct with all members zero, in C and C++. */
#ifdef __cplusplus
#define DTAN_DETAIL_ZERO                                                       \
  {                                                                            \
  }
#else
#define DTAN_DETAIL_ZERO {0}
#endif

const char *dtan_code_name(enum dtan_code code) {
  switch (code) {
  case DTAN_OK:
    return "OK";
  case DTAN_UNSUPPORTED_VERSION:
    return "UNSUPPORTED_VERSION";
  case DTAN_INVALID_VALUE:
    return "INVALID_VALUE";
  case DTAN_OUTSIDE_GRID:
    return "OUTSIDE_GRID";
  case DTAN_TRUNCATED:
    return "TRUNCATED";
  case DTAN_MALFORMED:
    return "MALFORMED";
  case DTAN_TOO_LARGE:
    return "TOO_LARGE";
  case DTAN_INVALID_TEXT:
    return "INVALID_TEXT";
  }
  return NULL;
}

/**
 * The length of a UTF-8 sequence, from its first octet (Section 4 of
 * RFC 3629).
 *
 * @param lead the first octet
 * @return the length, from 1 to 4, or 0 if no sequence starts with lead
 */
static unsigned dtan_detail_evt_utf8_length(unsigned char lead) {
  if (lead <= 0x7F) {
    return 1;
  }
  if (lead >= 0xC2 && lead <= 0xDF) {
    return 2;
  }
  if (lead >= 0xE0 && lead <= 0xEF) {
    return 3;
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    return 4;
  }
  return 0;
}

/**
 * The character of a well-formed UTF-8 sequence.
 *
 * @param octets the sequence
 * @param length its length, from 1 to 4, as dtan_detail_evt_utf8_length gives
 * it
 * @return its Unicode scalar value
 */
static uint32_t dtan_detail_evt_utf8_decode(const unsigned char *octets,
                                            unsigned length) {
  static const unsigned char lead_bits[DTAN_DETAIL_UTF8_MAX] = {0x7F, 0x1F,
                                                                0x0F, 0x07};
  uint32_t character = octets[0] & lead_bits[length - 1];
  unsigned i;

  for (i = 1; i < length; ++i) {
    character = character << 6 | (octets[i] & 0x3Fu);
  }
  return character;
}

/**
 * Adds one octet to a UTF-8 sequence, well-formed as in Section 4 of
 * RFC 3629 (DEC-3). After a complete sequence, the octet starts a new
 * one.
 *
 * @param utf8 the sequence
 * @param octet the octet
 * @param offset the offset of the octet
 * @return what the octet does to the sequence
 */
static enum dtan_detail_evt_utf8_result
dtan_detail_evt_utf8_push(struct dtan_detail_evt_utf8 *utf8,
                          unsigned char octet, uint64_t offset) {
  unsigned char low = 0x80;
  unsigned char high = 0xBF;

  if (utf8->size == utf8->length) {
    utf8->size = 0;
    utf8->length = dtan_detail_evt_utf8_length(octet);
    utf8->offset = offset;
    if (utf8->length == 0) {
      return DTAN_DETAIL_EVT_UTF8_INVALID;
    }
  } else {
    if (utf8->size == 1) {
      switch (utf8->octets[0]) {
      case 0xE0:
        low = 0xA0;
        break;
      case 0xED:
        high = 0x9F;
        break;
      case 0xF0:
        low = 0x90;
        break;
      case 0xF4:
        high = 0x8F;
        break;
      default:
        break;
      }
    }
    if (octet < low || octet > high) {
      return DTAN_DETAIL_EVT_UTF8_INVALID;
    }
  }
  utf8->octets[utf8->size] = octet;
  ++utf8->size;
  return utf8->size < utf8->length ? DTAN_DETAIL_EVT_UTF8_MORE
                                   : DTAN_DETAIL_EVT_UTF8_DONE;
}

/**
 * Gives every cell the initial state: the block 0x00 and no character.
 *
 * @param prv the composer's state
 */
static void dtan_detail_evt_clear(struct dtan_detail_evt_composer_prv *prv) {
  static const struct dtan_cell initial = DTAN_DETAIL_ZERO;
  size_t i;

  for (i = 0; i < prv->columns * prv->rows; ++i) {
    prv->cells[i] = initial;
  }
}

/**
 * Sets the blocks of a chunk (CMP-2).
 *
 * @param prv the composer's state
 * @param chunk the chunk
 */
static void
dtan_detail_evt_compose_blocks(struct dtan_detail_evt_composer_prv *prv,
                               const struct dtan_evt_chunk *chunk) {
  size_t i;

  for (i = 0; i < chunk->size && prv->next < prv->columns * prv->rows; ++i) {
    prv->cells[prv->next].block = chunk->octets[i];
    ++prv->next;
  }
}

/**
 * Sets the characters of a chunk, whole well-formed UTF-8 sequences
 * (CMP-3). The eraser is 0, so setting it removes the character.
 *
 * @param prv the composer's state
 * @param chunk the chunk
 */
static void
dtan_detail_evt_compose_text(struct dtan_detail_evt_composer_prv *prv,
                             const struct dtan_evt_chunk *chunk) {
  size_t i = 0;

  while (i < chunk->size && prv->next < prv->columns * prv->rows) {
    unsigned length = dtan_detail_evt_utf8_length(chunk->octets[i]);

    if (length == 0 || length > chunk->size - i) {
      return; /* not a chunk of the reader */
    }
    prv->cells[prv->next].character =
        dtan_detail_evt_utf8_decode(chunk->octets + i, length);
    ++prv->next;
    i += length;
  }
}

bool dtan_evt_composer_init(struct dtan_evt_composer *composer,
                            const struct dtan_header *header,
                            struct dtan_cell *cells, size_t count) {
  struct dtan_detail_evt_composer_prv *prv = &composer->prv;

  if (header->dimensions.x * header->dimensions.y > count) {
    return false;
  }
  prv->cells = cells;
  prv->columns = (size_t)header->dimensions.x;
  prv->rows = (size_t)header->dimensions.y;
  prv->next = 0;
  prv->text = false;
  dtan_detail_evt_clear(prv);
  return true;
}

void dtan_evt_composer_apply(struct dtan_evt_composer *composer,
                             const struct dtan_evt_event *event) {
  struct dtan_detail_evt_composer_prv *prv = &composer->prv;

  switch (event->type) {
  case DTAN_EVT_EVENT_FRAME:
    if (event->clear) {
      dtan_detail_evt_clear(prv);
    }
    break;
  case DTAN_EVT_EVENT_RUN:
    prv->text = event->run.text;
    if (event->run.x < prv->columns && event->run.y < prv->rows) {
      prv->next = (size_t)event->run.y * prv->columns + (size_t)event->run.x;
    } else {
      prv->next = prv->columns * prv->rows; /* nothing to set */
    }
    break;
  case DTAN_EVT_EVENT_CHUNK:
    if (prv->text) {
      dtan_detail_evt_compose_text(prv, &event->chunk);
    } else {
      dtan_detail_evt_compose_blocks(prv, &event->chunk);
    }
    break;
  case DTAN_EVT_EVENT_NONE:
  case DTAN_EVT_EVENT_HEADER:
  case DTAN_EVT_EVENT_END_OF_BLOCKS:
  case DTAN_EVT_EVENT_END_OF_TEXT:
  case DTAN_EVT_EVENT_END_OF_STREAM:
  case DTAN_EVT_EVENT_ERROR:
    break;
  }
}

uint32_t dtan_braille(unsigned char block) {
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
static enum dtan_detail_evt_leb128_reader_result
dtan_detail_evt_leb128_read(struct dtan_detail_evt_leb128_reader *leb128,
                            unsigned char octet, uint64_t offset) {
  uint64_t bits = octet & 0x7F;
  enum dtan_detail_evt_leb128_reader_result result;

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
    return DTAN_DETAIL_EVT_LEB128_READER_MORE;
  }
  if (octet == 0 && leb128->shift != 0) {
    return DTAN_DETAIL_EVT_LEB128_READER_MALFORMED;
  }
  result = leb128->too_large ? DTAN_DETAIL_EVT_LEB128_READER_TOO_LARGE
                             : DTAN_DETAIL_EVT_LEB128_READER_DONE;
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
static size_t dtan_detail_evt_leb128_write(uint64_t value, unsigned char *out) {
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
enum dtan_detail_evt_token {
  DTAN_DETAIL_EVT_CLEAR = 0x01,
  DTAN_DETAIL_EVT_START_OF_RUN = 0x02,
  DTAN_DETAIL_EVT_END_OF_BLOCKS = 0xFE,
  DTAN_DETAIL_EVT_END_OF_TEXT = 0xFD,
  DTAN_DETAIL_EVT_END_OF_STREAM = 0xFF
};

/** The fourcc (Section 5). */
static const unsigned char dtan_detail_evt_fourcc[4] = {0x64, 0x74, 0x61, 0x6E};

/**
 * Gives an error, from now on.
 *
 * @param prv the reader's state
 * @param code the code of the error
 * @param offset the offset of the error
 * @param[out] event the error
 * @return 0, the number of octets used
 */
static size_t dtan_detail_evt_fail(struct dtan_detail_evt_reader_prv *prv,
                                   enum dtan_code code, uint64_t offset,
                                   struct dtan_evt_event *event) {
  prv->state = DTAN_DETAIL_EVT_STATE_ERROR;
  prv->error.type = DTAN_EVT_EVENT_ERROR;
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
static size_t dtan_detail_evt_token(struct dtan_detail_evt_reader_prv *prv,
                                    enum dtan_evt_event_type type,
                                    enum dtan_detail_evt_state next,
                                    struct dtan_evt_event *event) {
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
static enum dtan_detail_evt_state
dtan_detail_evt_layer(const struct dtan_detail_evt_reader_prv *prv) {
  return prv->run.head.text ? DTAN_DETAIL_EVT_STATE_TEXT
                            : DTAN_DETAIL_EVT_STATE_BLOCKS;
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
dtan_detail_evt_read_fourcc(struct dtan_detail_evt_reader_prv *prv,
                            unsigned char octet, struct dtan_evt_event *event) {
  if (octet != dtan_detail_evt_fourcc[prv->offset]) {
    return dtan_detail_evt_fail(prv, DTAN_MALFORMED, prv->offset, event);
  }
  prv->state = prv->offset + 1 == sizeof dtan_detail_evt_fourcc
                   ? DTAN_DETAIL_EVT_STATE_MAJOR
                   : DTAN_DETAIL_EVT_STATE_FOURCC;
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
static size_t dtan_detail_evt_read_field(struct dtan_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dtan_evt_event *event) {
  enum dtan_detail_evt_leb128_reader_result result =
      dtan_detail_evt_leb128_read(&prv->leb128, octet, prv->offset);
  uint64_t value = prv->leb128.value;

  if (result == DTAN_DETAIL_EVT_LEB128_READER_MALFORMED) {
    return dtan_detail_evt_fail(prv, DTAN_MALFORMED, prv->offset, event);
  }
  if (result == DTAN_DETAIL_EVT_LEB128_READER_TOO_LARGE) {
    return dtan_detail_evt_fail(prv, DTAN_TOO_LARGE, prv->leb128.offset, event);
  }
  ++prv->offset;
  if (result == DTAN_DETAIL_EVT_LEB128_READER_MORE) {
    return 1;
  }
  switch (prv->state) {
  case DTAN_DETAIL_EVT_STATE_MAJOR:
    if (value != DTAN_SPEC_MAJOR) {
      return dtan_detail_evt_fail(prv, DTAN_UNSUPPORTED_VERSION,
                                  prv->leb128.offset, event);
    }
    prv->header.version.major = value;
    prv->state = DTAN_DETAIL_EVT_STATE_MINOR;
    break;
  case DTAN_DETAIL_EVT_STATE_MINOR:
    if (value != DTAN_SPEC_MINOR) {
      return dtan_detail_evt_fail(prv, DTAN_UNSUPPORTED_VERSION,
                                  prv->leb128.offset, event);
    }
    prv->header.version.minor = value;
    prv->state = DTAN_DETAIL_EVT_STATE_UPDATE;
    break;
  case DTAN_DETAIL_EVT_STATE_UPDATE:
    prv->header.version.update = value;
    prv->state = DTAN_DETAIL_EVT_STATE_COLUMNS;
    break;
  case DTAN_DETAIL_EVT_STATE_COLUMNS:
    if (value == 0) {
      return dtan_detail_evt_fail(prv, DTAN_INVALID_VALUE, prv->leb128.offset,
                                  event);
    }
    prv->header.dimensions.x = value;
    prv->state = DTAN_DETAIL_EVT_STATE_ROWS;
    break;
  case DTAN_DETAIL_EVT_STATE_ROWS:
    if (value == 0) {
      return dtan_detail_evt_fail(prv, DTAN_INVALID_VALUE, prv->leb128.offset,
                                  event);
    }
    if (prv->header.dimensions.x > UINT64_MAX / value) {
      return dtan_detail_evt_fail(prv, DTAN_TOO_LARGE, prv->leb128.offset,
                                  event);
    }
    prv->header.dimensions.y = value;
    prv->state = DTAN_DETAIL_EVT_STATE_FRAME_RATE;
    break;
  case DTAN_DETAIL_EVT_STATE_FRAME_RATE:
    prv->header.frame_rate = value;
    prv->state = DTAN_DETAIL_EVT_STATE_FRAME;
    event->type = DTAN_EVT_EVENT_HEADER;
    event->offset = 0;
    event->header = prv->header;
    break;
  case DTAN_DETAIL_EVT_STATE_X:
    if (value >= prv->header.dimensions.x) {
      return dtan_detail_evt_fail(prv, DTAN_OUTSIDE_GRID, prv->leb128.offset,
                                  event);
    }
    prv->run.head.x = value;
    prv->run.cells_left = prv->header.dimensions.x - value;
    prv->state = DTAN_DETAIL_EVT_STATE_Y;
    break;
  case DTAN_DETAIL_EVT_STATE_Y:
    if (value >= prv->header.dimensions.y) {
      return dtan_detail_evt_fail(prv, DTAN_OUTSIDE_GRID, prv->leb128.offset,
                                  event);
    }
    prv->run.head.y = value;
    prv->state = DTAN_DETAIL_EVT_STATE_COUNT;
    break;
  case DTAN_DETAIL_EVT_STATE_COUNT:
    prv->run.head.count = value;
    prv->run.data_left = value;
    prv->state =
        value == 0 ? dtan_detail_evt_layer(prv) : DTAN_DETAIL_EVT_STATE_DATA;
    event->type = DTAN_EVT_EVENT_RUN;
    event->offset = prv->run.offset;
    event->run = prv->run.head;
    break;
  case DTAN_DETAIL_EVT_STATE_FOURCC:
  case DTAN_DETAIL_EVT_STATE_FRAME:
  case DTAN_DETAIL_EVT_STATE_BLOCKS:
  case DTAN_DETAIL_EVT_STATE_TEXT:
  case DTAN_DETAIL_EVT_STATE_DATA:
  case DTAN_DETAIL_EVT_STATE_END:
  case DTAN_DETAIL_EVT_STATE_ERROR:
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
static size_t dtan_detail_evt_read_frame(struct dtan_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dtan_evt_event *event) {
  if (octet == DTAN_DETAIL_EVT_END_OF_STREAM) {
    return dtan_detail_evt_token(prv, DTAN_EVT_EVENT_END_OF_STREAM,
                                 DTAN_DETAIL_EVT_STATE_END, event);
  }
  if (octet == DTAN_DETAIL_EVT_CLEAR) {
    event->clear = true;
    return dtan_detail_evt_token(prv, DTAN_EVT_EVENT_FRAME,
                                 DTAN_DETAIL_EVT_STATE_BLOCKS, event);
  }
  if (octet != DTAN_DETAIL_EVT_START_OF_RUN &&
      octet != DTAN_DETAIL_EVT_END_OF_BLOCKS) {
    return dtan_detail_evt_fail(prv, DTAN_MALFORMED, prv->offset, event);
  }
  event->type = DTAN_EVT_EVENT_FRAME;
  event->offset = prv->offset;
  prv->state = DTAN_DETAIL_EVT_STATE_BLOCKS;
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
static size_t dtan_detail_evt_read_layer(struct dtan_detail_evt_reader_prv *prv,
                                         unsigned char octet,
                                         struct dtan_evt_event *event) {
  bool text = prv->state == DTAN_DETAIL_EVT_STATE_TEXT;

  if (octet == DTAN_DETAIL_EVT_START_OF_RUN) {
    prv->run.head.text = text;
    prv->run.offset = prv->offset;
    prv->state = DTAN_DETAIL_EVT_STATE_X;
    ++prv->offset;
    return 1;
  }
  if (!text && octet == DTAN_DETAIL_EVT_END_OF_BLOCKS) {
    return dtan_detail_evt_token(prv, DTAN_EVT_EVENT_END_OF_BLOCKS,
                                 DTAN_DETAIL_EVT_STATE_TEXT, event);
  }
  if (text && octet == DTAN_DETAIL_EVT_END_OF_TEXT) {
    return dtan_detail_evt_token(prv, DTAN_EVT_EVENT_END_OF_TEXT,
                                 DTAN_DETAIL_EVT_STATE_FRAME, event);
  }
  return dtan_detail_evt_fail(prv, DTAN_MALFORMED, prv->offset, event);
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
dtan_detail_evt_read_blocks(struct dtan_detail_evt_reader_prv *prv,
                            const unsigned char *data, size_t size,
                            struct dtan_evt_event *event) {
  uint64_t limit = prv->run.data_left < prv->run.cells_left
                       ? prv->run.data_left
                       : prv->run.cells_left;
  size_t used = limit < size ? (size_t)limit : size;

  if (limit == 0) {
    return dtan_detail_evt_fail(prv, DTAN_OUTSIDE_GRID, prv->offset, event);
  }
  event->type = DTAN_EVT_EVENT_CHUNK;
  event->offset = prv->offset;
  event->chunk.octets = data;
  event->chunk.size = used;
  prv->run.data_left -= used;
  prv->run.cells_left -= used;
  prv->offset += used;
  prv->state = prv->run.data_left == 0 ? dtan_detail_evt_layer(prv)
                                       : DTAN_DETAIL_EVT_STATE_DATA;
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
static size_t dtan_detail_evt_read_text(struct dtan_detail_evt_reader_prv *prv,
                                        const unsigned char *data, size_t size,
                                        struct dtan_evt_event *event) {
  size_t end = prv->run.data_left < size ? (size_t)prv->run.data_left : size;
  bool carried = prv->utf8.size < prv->utf8.length;
  uint64_t start = prv->offset;
  size_t used = 0;
  size_t whole = 0;
  enum dtan_code code = DTAN_OK;

  while (used < end && code == DTAN_OK) {
    enum dtan_detail_evt_utf8_result result =
        dtan_detail_evt_utf8_push(&prv->utf8, data[used], prv->offset);

    if (result == DTAN_DETAIL_EVT_UTF8_INVALID) {
      code = DTAN_INVALID_TEXT;
    } else if (result == DTAN_DETAIL_EVT_UTF8_DONE &&
               prv->run.cells_left == 0) {
      code = DTAN_OUTSIDE_GRID;
    } else {
      ++used;
      ++prv->offset;
      --prv->run.data_left;
      if (result == DTAN_DETAIL_EVT_UTF8_DONE) {
        --prv->run.cells_left;
        whole = used;
        if (carried) {
          break;
        }
      }
    }
  }
  if (code == DTAN_OK && prv->run.data_left == 0 &&
      prv->utf8.size < prv->utf8.length) {
    code = DTAN_INVALID_TEXT; /* the run ends inside a sequence */
  }
  if (code != DTAN_OK && whole == 0) {
    return dtan_detail_evt_fail(prv, code, prv->utf8.offset, event);
  }
  if (code != DTAN_OK) { /* the next call reads the rest again */
    prv->offset = start + whole;
    prv->run.data_left += used - whole;
    prv->utf8.size = 0;
    prv->utf8.length = 0;
    used = whole;
  }
  prv->state = prv->run.data_left == 0 ? dtan_detail_evt_layer(prv)
                                       : DTAN_DETAIL_EVT_STATE_DATA;
  if (whole == 0) {
    return used; /* no event: a sequence goes on past the input */
  }
  event->type = DTAN_EVT_EVENT_CHUNK;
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

void dtan_evt_reader_init(struct dtan_evt_reader *reader) {
  static const struct dtan_evt_reader initial = DTAN_DETAIL_ZERO;

  *reader = initial;
}

size_t dtan_evt_reader_feed(struct dtan_evt_reader *reader,
                            const unsigned char *data, size_t size,
                            struct dtan_evt_event *event) {
  static const struct dtan_evt_event none = DTAN_DETAIL_ZERO;
  struct dtan_detail_evt_reader_prv *prv = &reader->prv;
  size_t used = 0;

  if (prv->state == DTAN_DETAIL_EVT_STATE_ERROR) {
    *event = prv->error;
    return 0;
  }
  *event = none;
  if (prv->state == DTAN_DETAIL_EVT_STATE_END) {
    return size; /* STR-2 */
  }
  while (used < size && event->type == DTAN_EVT_EVENT_NONE) {
    unsigned char octet = data[used];

    switch (prv->state) {
    case DTAN_DETAIL_EVT_STATE_FOURCC:
      used += dtan_detail_evt_read_fourcc(prv, octet, event);
      break;
    case DTAN_DETAIL_EVT_STATE_MAJOR:
    case DTAN_DETAIL_EVT_STATE_MINOR:
    case DTAN_DETAIL_EVT_STATE_UPDATE:
    case DTAN_DETAIL_EVT_STATE_COLUMNS:
    case DTAN_DETAIL_EVT_STATE_ROWS:
    case DTAN_DETAIL_EVT_STATE_FRAME_RATE:
    case DTAN_DETAIL_EVT_STATE_X:
    case DTAN_DETAIL_EVT_STATE_Y:
    case DTAN_DETAIL_EVT_STATE_COUNT:
      used += dtan_detail_evt_read_field(prv, octet, event);
      break;
    case DTAN_DETAIL_EVT_STATE_FRAME:
      used += dtan_detail_evt_read_frame(prv, octet, event);
      break;
    case DTAN_DETAIL_EVT_STATE_BLOCKS:
    case DTAN_DETAIL_EVT_STATE_TEXT:
      used += dtan_detail_evt_read_layer(prv, octet, event);
      break;
    case DTAN_DETAIL_EVT_STATE_DATA:
      if (prv->run.head.text) {
        used += dtan_detail_evt_read_text(prv, data + used, size - used, event);
      } else {
        used +=
            dtan_detail_evt_read_blocks(prv, data + used, size - used, event);
      }
      break;
    case DTAN_DETAIL_EVT_STATE_END:
    case DTAN_DETAIL_EVT_STATE_ERROR:
      break; /* not reached: an event ends the loop */
    }
  }
  return used;
}

void dtan_evt_reader_finish(struct dtan_evt_reader *reader,
                            struct dtan_evt_event *event) {
  static const struct dtan_evt_event none = DTAN_DETAIL_ZERO;
  struct dtan_detail_evt_reader_prv *prv = &reader->prv;

  if (prv->state == DTAN_DETAIL_EVT_STATE_ERROR) {
    *event = prv->error;
    return;
  }
  *event = none;
  if (prv->state == DTAN_DETAIL_EVT_STATE_END) {
    event->type = DTAN_EVT_EVENT_END_OF_STREAM;
    event->offset = prv->offset - 1; /* the end-of-stream token */
    return;
  }
  event->type = DTAN_EVT_EVENT_ERROR;
  if (prv->state == DTAN_DETAIL_EVT_STATE_DATA && prv->run.head.text &&
      prv->utf8.size < prv->utf8.length) {
    /* ERR-5: the run, cut short, ends inside a sequence (DEC-3). */
    event->code = DTAN_INVALID_TEXT;
    event->offset = prv->utf8.offset;
  } else {
    event->code = DTAN_TRUNCATED;
    event->offset = prv->offset;
  }
}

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

#endif /* DTAN_IMPLEMENTATION */
