/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 *
 * The unit tests: one SUITE per unit, the reader, the writer, the
 * composer and the internal sub-APIs of dots.h.
 */

#define DOTS_IMPLEMENTATION
#include "dots.h"

#include "greatest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

TEST code_names(void) {
  ASSERT_STR_EQ("OK", dots_code_name(DOTS_OK));
  ASSERT_STR_EQ("TOO_LARGE", dots_code_name(DOTS_TOO_LARGE));
  ASSERT_EQ(NULL, dots_code_name((enum dots_code)7));
  PASS();
}

/* A header with multi-octet values, frame-rate MAX_VALUE among them. */
TEST header(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x85, 0x01, 0xC8, 0x01, 0x04,
      0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01, 0xFF};
  struct dots_reader reader;
  struct dots_event event;
  size_t used;

  dots_reader_init(&reader);
  used = dots_reader_feed(&reader, stream, sizeof stream, &event);
  ASSERT_EQ(sizeof stream - 1, used);
  ASSERT_EQ(DOTS_EVENT_HEADER, event.type);
  ASSERT_EQ(0, event.header.version.major);
  ASSERT_EQ(3, event.header.version.minor);
  ASSERT_EQ(133, event.header.version.update);
  ASSERT_EQ(200, event.header.dimensions.x);
  ASSERT_EQ(4, event.header.dimensions.y);
  ASSERT_EQ(UINT64_MAX, event.header.frame_rate);
  PASS();
}

/* A header of 2^32 columns and 2^32 rows: TOO_LARGE at rows (HDR-4). */
TEST header_too_large(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x80, 0x80, 0x80,
      0x80, 0x10, 0x80, 0x80, 0x80, 0x80, 0x10, 0x00, 0xFF};
  struct dots_reader reader;
  struct dots_event event;

  dots_reader_init(&reader);
  dots_reader_feed(&reader, stream, sizeof stream, &event);
  ASSERT_EQ(DOTS_EVENT_ERROR, event.type);
  ASSERT_EQ(DOTS_TOO_LARGE, event.code);
  ASSERT_EQ(12, event.offset);
  PASS();
}

/* The events of two frames, fed whole, then octets after the end. */
TEST events(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x10, 0x04, 0x0A, 0x01,
      0x02, 0x03, 0x01, 0x02, 0x39, 0x47, 0xFE, 0xFE, 0xFF, 0x05};
  static const enum dots_event_type types[] = {
      DOTS_EVENT_HEADER,        DOTS_EVENT_FRAME,         DOTS_EVENT_RUN,
      DOTS_EVENT_CHUNK,         DOTS_EVENT_END_OF_BLOCKS, DOTS_EVENT_FRAME,
      DOTS_EVENT_END_OF_BLOCKS, DOTS_EVENT_END_OF_STREAM, DOTS_EVENT_NONE};
  static const uint64_t offsets[] = {0, 10, 11, 15, 17, 18, 18, 19, 0};
  struct dots_reader reader;
  struct dots_event event;
  size_t at = 0;
  size_t i;

  dots_reader_init(&reader);
  for (i = 0; i < sizeof types / sizeof types[0]; ++i) {
    at += dots_reader_feed(&reader, stream + at, sizeof stream - at, &event);
    ASSERT_EQ(types[i], event.type);
    ASSERT_EQ(offsets[i], event.offset);
    if (i == 1) {
      ASSERT(event.clear);
    } else if (i == 2) {
      ASSERT_EQ(3, event.run.x);
      ASSERT_EQ(1, event.run.y);
      ASSERT_EQ(2, event.run.count);
    } else if (i == 3) {
      ASSERT_EQ(stream + 15, event.chunk.octets);
      ASSERT_EQ(2, event.chunk.size);
    } else if (i == 5) {
      ASSERT_FALSE(event.clear);
    }
  }
  ASSERT_EQ(sizeof stream, at);
  dots_reader_finish(&reader, &event);
  ASSERT_EQ(DOTS_EVENT_END_OF_STREAM, event.type);
  ASSERT_EQ(19, event.offset);
  PASS();
}

/*
 * A run at column 14 of 16 with 3 blocks, fed in chunks of every size:
 * the 2 blocks inside the grid come first, whatever the chunks cut, then
 * OUTSIDE_GRID at the third (DEC-3).
 */
TEST blocks_outside(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x10, 0x04, 0x0A,
      0x02, 0x0E, 0x00, 0x03, 0xAA, 0xBB, 0xCC, 0xFE, 0xFF};
  static char message[32]; /* greatest prints it after the test returns */
  size_t chunk;

  for (chunk = 1; chunk <= sizeof stream; ++chunk) {
    struct dots_reader reader;
    struct dots_event event;
    unsigned char blocks[sizeof stream];
    size_t blocks_size = 0;
    size_t at = 0;
    int failed = 0;

    snprintf(message, sizeof message, "in chunks of %lu", (unsigned long)chunk);
    dots_reader_init(&reader);
    while (at < sizeof stream && !failed) {
      size_t end = at + chunk < sizeof stream ? at + chunk : sizeof stream;

      while (at < end && !failed) {
        size_t used = dots_reader_feed(&reader, stream + at, end - at, &event);

        ASSERTm(message, used > 0 || event.type != DOTS_EVENT_NONE);
        if (event.type == DOTS_EVENT_CHUNK) {
          ASSERT_EQm(message, 14 + blocks_size, event.offset);
          memcpy(blocks + blocks_size, event.chunk.octets, event.chunk.size);
          blocks_size += event.chunk.size;
        }
        failed = event.type == DOTS_EVENT_ERROR;
        at += used;
      }
    }
    dots_reader_finish(&reader, &event);
    ASSERT_EQm(message, DOTS_EVENT_ERROR, event.type);
    ASSERT_EQm(message, DOTS_OUTSIDE_GRID, event.code);
    ASSERT_EQm(message, 16, event.offset);
    ASSERT_EQm(message, 2, blocks_size);
    ASSERT_MEM_EQm(message, stream + 14, blocks, blocks_size);
  }
  PASS();
}

SUITE(reader) {
  RUN_TEST(code_names);
  RUN_TEST(header);
  RUN_TEST(header_too_large);
  RUN_TEST(events);
  RUN_TEST(blocks_outside);
}

/*
 * Events for the writer. Designated initializers are not C++11, so
 * each is made by a function.
 */
static struct dots_event header_event(uint64_t major, uint64_t minor,
                                      uint64_t columns, uint64_t rows) {
  struct dots_event event = DOTS_DETAIL_ZERO;

  event.type = DOTS_EVENT_HEADER;
  event.header.version.major = major;
  event.header.version.minor = minor;
  event.header.dimensions.x = columns;
  event.header.dimensions.y = rows;
  event.header.frame_rate = 10;
  return event;
}

static struct dots_event frame_event(bool clear) {
  struct dots_event event = DOTS_DETAIL_ZERO;

  event.type = DOTS_EVENT_FRAME;
  event.clear = clear;
  return event;
}

static struct dots_event run_event(uint64_t x, uint64_t y, uint64_t count) {
  struct dots_event event = DOTS_DETAIL_ZERO;

  event.type = DOTS_EVENT_RUN;
  event.run.x = x;
  event.run.y = y;
  event.run.count = count;
  return event;
}

static struct dots_event chunk_event(const unsigned char *octets, size_t size) {
  struct dots_event event = DOTS_DETAIL_ZERO;

  event.type = DOTS_EVENT_CHUNK;
  event.chunk.octets = octets;
  event.chunk.size = size;
  return event;
}

static struct dots_event token_event(enum dots_event_type type) {
  struct dots_event event = DOTS_DETAIL_ZERO;

  event.type = type;
  return event;
}

/* Writes an event, with room for any. */
static struct dots_writer_result put(struct dots_writer *writer,
                                     struct dots_event event) {
  unsigned char out[DOTS_WRITER_MAX];

  return dots_writer_put(writer, &event, out, sizeof out);
}

/* Starts a stream of 16 x 4 cells, and a frame without a clear. */
static void start(struct dots_writer *writer) {
  dots_writer_init(writer);
  put(writer, header_event(0, 3, 16, 4));
  put(writer, frame_event(false));
}

/*
 * Writes an event and appends its octets to stream, which holds size
 * octets of capacity. Gives OK only if they fit.
 */
static enum dots_writer_status append(struct dots_writer *writer,
                                      const struct dots_event *event,
                                      unsigned char *stream, size_t capacity,
                                      size_t *size) {
  unsigned char out[DOTS_WRITER_MAX];
  struct dots_writer_result result =
      dots_writer_put(writer, event, out, sizeof out);

  if (result.status != DOTS_WRITER_OK) {
    return result.status;
  }
  if (result.size > capacity - *size) {
    return DOTS_WRITER_NO_SPACE;
  }
  if (result.size > 0) {
    memcpy(stream + *size, result.octets, result.size);
  }
  *size += result.size;
  return DOTS_WRITER_OK;
}

#define ASSERT_WRITTEN(result) ASSERT_EQ(DOTS_WRITER_OK, (result).status)

#define ASSERT_REFUSED(status_, code_, result)                                 \
  do {                                                                         \
    struct dots_writer_result refused = (result);                              \
                                                                               \
    ASSERT_EQ(status_, refused.status);                                        \
    ASSERT_EQ(code_, refused.code);                                            \
    ASSERT_EQ(NULL, refused.octets);                                           \
    ASSERT_EQ(0, refused.size);                                                \
  } while (0)

/*
 * The stream of the reader's test events, written: a frame without a
 * clear is written as nothing.
 */
TEST writer_stream(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x10, 0x04, 0x0A,
      0x01, 0x02, 0x03, 0x01, 0x02, 0x39, 0x47, 0xFE, 0xFE, 0xFF};
  static const unsigned char blocks[] = {0x39, 0x47};
  struct dots_event events[8];
  unsigned char out[sizeof stream];
  struct dots_writer writer;
  size_t size = 0;
  size_t i;

  events[0] = header_event(0, 3, 16, 4);
  events[1] = frame_event(true);
  events[2] = run_event(3, 1, 2);
  events[3] = chunk_event(blocks, sizeof blocks);
  events[4] = token_event(DOTS_EVENT_END_OF_BLOCKS);
  events[5] = frame_event(false);
  events[6] = token_event(DOTS_EVENT_END_OF_BLOCKS);
  events[7] = token_event(DOTS_EVENT_END_OF_STREAM);
  dots_writer_init(&writer);
  for (i = 0; i < sizeof events / sizeof events[0]; ++i) {
    ASSERT_EQ(DOTS_WRITER_OK,
              append(&writer, &events[i], out, sizeof out, &size));
  }
  ASSERT_EQ(sizeof stream, size);
  ASSERT_MEM_EQ(stream, out, size);
  PASS();
}

/* A header of the most octets: DOTS_WRITER_MAX. */
TEST writer_max(void) {
  struct dots_event header = header_event(0, 3, 1, 1);
  unsigned char out[DOTS_WRITER_MAX];
  struct dots_writer writer;
  struct dots_writer_result result;

  header.header.version.update = UINT64_MAX;
  header.header.frame_rate = UINT64_MAX;
  dots_writer_init(&writer);
  result = dots_writer_put(&writer, &header, out, sizeof out);
  ASSERT_WRITTEN(result);
  ASSERT_EQ(4 + 1 + 1 + 10 + 1 + 1 + 10, result.size);
  PASS();
}

/* Events the stream has no place for next. */
TEST writer_out_of_order(void) {
  static const unsigned char block = 0;
  struct dots_writer writer;

  dots_writer_init(&writer);
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, frame_event(true)));
  start(&writer);
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, header_event(0, 3, 16, 4)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, frame_event(true)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, token_event(DOTS_EVENT_END_OF_STREAM)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, chunk_event(&block, 1)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, token_event(DOTS_EVENT_NONE)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, token_event(DOTS_EVENT_ERROR)));
  ASSERT_WRITTEN(put(&writer, token_event(DOTS_EVENT_END_OF_BLOCKS)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, run_event(0, 0, 1)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, token_event(DOTS_EVENT_END_OF_BLOCKS)));
  ASSERT_WRITTEN(put(&writer, token_event(DOTS_EVENT_END_OF_STREAM)));
  ASSERT_REFUSED(DOTS_WRITER_OUT_OF_ORDER, DOTS_OK,
                 put(&writer, frame_event(true)));
  PASS();
}

/* A chunk past the count of its run, then one that fits. */
TEST writer_past_count(void) {
  static const unsigned char blocks[] = {1, 2, 3};
  struct dots_writer writer;

  start(&writer);
  ASSERT_WRITTEN(put(&writer, run_event(0, 0, 2)));
  ASSERT_WRITTEN(put(&writer, chunk_event(blocks, 1)));
  ASSERT_REFUSED(DOTS_WRITER_PAST_COUNT, DOTS_OK,
                 put(&writer, chunk_event(blocks, 2)));
  ASSERT_WRITTEN(put(&writer, chunk_event(blocks, 1)));
  ASSERT_WRITTEN(put(&writer, token_event(DOTS_EVENT_END_OF_BLOCKS)));
  PASS();
}

/*
 * Octets that do not fit, then the same event with room. A chunk is
 * not copied: it needs no room, and its octets are its own.
 */
TEST writer_no_space(void) {
  static const unsigned char blocks[] = {1, 2};
  struct dots_event header = header_event(0, 3, 16, 4);
  struct dots_event chunk = chunk_event(blocks, sizeof blocks);
  unsigned char out[DOTS_WRITER_MAX];
  struct dots_writer writer;
  struct dots_writer_result result;

  dots_writer_init(&writer);
  ASSERT_REFUSED(DOTS_WRITER_NO_SPACE, DOTS_OK,
                 dots_writer_put(&writer, &header, out, 9));
  result = dots_writer_put(&writer, &header, out, 10);
  ASSERT_WRITTEN(result);
  ASSERT_EQ(out, result.octets);
  ASSERT_EQ(10, result.size);
  ASSERT_WRITTEN(put(&writer, frame_event(false)));
  ASSERT_WRITTEN(put(&writer, run_event(0, 0, sizeof blocks)));
  result = dots_writer_put(&writer, &chunk, NULL, 0);
  ASSERT_WRITTEN(result);
  ASSERT_EQ(blocks, result.octets);
  ASSERT_EQ(sizeof blocks, result.size);
  PASS();
}

/* Headers that break HDR-1, HDR-3 and HDR-4. */
TEST writer_ill_formed_header(void) {
  struct dots_writer writer;

  dots_writer_init(&writer);
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_UNSUPPORTED_VERSION,
                 put(&writer, header_event(1, 1, 16, 4)));
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_UNSUPPORTED_VERSION,
                 put(&writer, header_event(0, 2, 16, 4)));
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_INVALID_VALUE,
                 put(&writer, header_event(0, 3, 0, 4)));
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_INVALID_VALUE,
                 put(&writer, header_event(0, 3, 16, 0)));
  ASSERT_REFUSED(
      DOTS_WRITER_ILL_FORMED, DOTS_TOO_LARGE,
      put(&writer, header_event(0, 3, UINT64_C(1) << 32, UINT64_C(1) << 32)));
  ASSERT_WRITTEN(put(
      &writer, header_event(0, 3, UINT64_C(1) << 32, (UINT64_C(1) << 32) - 1)));
  PASS();
}

/*
 * Runs that break RUN-2 and DEC-3: a run whose blocks go past the row is
 * refused before its data.
 */
TEST writer_ill_formed_run(void) {
  static const unsigned char blocks[] = {1, 2};
  struct dots_writer writer;

  start(&writer);
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_OUTSIDE_GRID,
                 put(&writer, run_event(16, 0, 1)));
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_OUTSIDE_GRID,
                 put(&writer, run_event(0, 4, 1)));
  ASSERT_REFUSED(DOTS_WRITER_ILL_FORMED, DOTS_OUTSIDE_GRID,
                 put(&writer, run_event(15, 0, 2)));
  ASSERT_WRITTEN(put(&writer, run_event(14, 0, sizeof blocks)));
  ASSERT_WRITTEN(put(&writer, chunk_event(blocks, 1)));
  ASSERT_WRITTEN(put(&writer, chunk_event(blocks + 1, 1)));
  ASSERT_WRITTEN(put(&writer, token_event(DOTS_EVENT_END_OF_BLOCKS)));
  PASS();
}

/* Events with their chunks merged: the octets of all in a row. */
struct trace {
  struct dots_event events[16];
  size_t count;
  unsigned char data[64];
  size_t size;
};

/* Adds an event other than NONE; returns 0 if the trace is full. */
static int trace_add(struct trace *trace, const struct dots_event *event) {
  size_t i;

  if (event->type == DOTS_EVENT_NONE) {
    return 1;
  }
  if (event->type == DOTS_EVENT_CHUNK) {
    if (trace->size + event->chunk.size > sizeof trace->data) {
      return 0;
    }
    for (i = 0; i < event->chunk.size; ++i) {
      trace->data[trace->size + i] = event->chunk.octets[i];
    }
    trace->size += event->chunk.size;
    if (trace->count > 0 &&
        trace->events[trace->count - 1].type == DOTS_EVENT_CHUNK) {
      return 1;
    }
  }
  if (trace->count == sizeof trace->events / sizeof trace->events[0]) {
    return 0;
  }
  trace->events[trace->count] = *event;
  ++trace->count;
  return 1;
}

/* Whether two events of traces say the same, apart from offset. */
static int same_event(const struct dots_event *a, const struct dots_event *b) {
  if (a->type != b->type) {
    return 0;
  }
  switch (a->type) {
  case DOTS_EVENT_HEADER:
    return a->header.version.major == b->header.version.major &&
           a->header.version.minor == b->header.version.minor &&
           a->header.version.update == b->header.version.update &&
           a->header.dimensions.x == b->header.dimensions.x &&
           a->header.dimensions.y == b->header.dimensions.y &&
           a->header.frame_rate == b->header.frame_rate;
  case DOTS_EVENT_FRAME:
    return a->clear == b->clear;
  case DOTS_EVENT_RUN:
    return a->run.x == b->run.x && a->run.y == b->run.y &&
           a->run.count == b->run.count;
  case DOTS_EVENT_ERROR:
    return a->code == b->code;
  case DOTS_EVENT_NONE:
  case DOTS_EVENT_CHUNK:
  case DOTS_EVENT_END_OF_BLOCKS:
  case DOTS_EVENT_END_OF_STREAM:
    return 1;
  }
  return 0;
}

/*
 * Writes a full stream from events, then reads it with a new reader in
 * chunks of every size: the same events, and the same run data, come
 * back.
 */
TEST writer_then_reader(void) {
  static const unsigned char blocks[] = {0x01, 0x80, 0xFF, 0x00, 0x39, 0x47};
  struct dots_event events[16];
  struct trace written = DOTS_DETAIL_ZERO;
  unsigned char stream[128];
  struct dots_writer writer;
  size_t count = 0;
  size_t size = 0;
  size_t chunk;
  size_t i;

  events[count++] = header_event(0, 3, 4, 2);
  events[count++] = frame_event(false);
  events[count++] = run_event(0, 0, 4);
  events[count++] = chunk_event(blocks, 2);
  events[count++] = chunk_event(blocks + 2, 2);
  events[count++] = run_event(1, 1, 2);
  events[count++] = chunk_event(blocks + 4, 1);
  events[count++] = chunk_event(blocks + 5, 1);
  events[count++] = token_event(DOTS_EVENT_END_OF_BLOCKS);
  events[count++] = frame_event(true);
  events[count++] = token_event(DOTS_EVENT_END_OF_BLOCKS);
  events[count++] = token_event(DOTS_EVENT_END_OF_STREAM);

  dots_writer_init(&writer);
  for (i = 0; i < count; ++i) {
    ASSERT_EQ(DOTS_WRITER_OK,
              append(&writer, &events[i], stream, sizeof stream, &size));
    ASSERT(trace_add(&written, &events[i]));
  }

  for (chunk = 1; chunk <= size; ++chunk) {
    struct trace read = DOTS_DETAIL_ZERO;
    struct dots_reader reader;
    struct dots_event event;
    size_t at = 0;

    dots_reader_init(&reader);
    while (at < size) {
      size_t end = at + chunk < size ? at + chunk : size;

      while (at < end) {
        at += dots_reader_feed(&reader, stream + at, end - at, &event);
        ASSERT(event.type != DOTS_EVENT_ERROR);
        ASSERT(trace_add(&read, &event));
      }
    }
    dots_reader_finish(&reader, &event);
    ASSERT_EQ(DOTS_EVENT_END_OF_STREAM, event.type);
    ASSERT_EQ(written.count, read.count);
    for (i = 0; i < written.count; ++i) {
      ASSERT(same_event(&written.events[i], &read.events[i]));
    }
    ASSERT_EQ(written.size, read.size);
    ASSERT_MEM_EQ(written.data, read.data, written.size);
  }
  PASS();
}

SUITE(writer) {
  RUN_TEST(writer_stream);
  RUN_TEST(writer_max);
  RUN_TEST(writer_out_of_order);
  RUN_TEST(writer_past_count);
  RUN_TEST(writer_no_space);
  RUN_TEST(writer_ill_formed_header);
  RUN_TEST(writer_ill_formed_run);
  RUN_TEST(writer_then_reader);
}

/* A leb128, and what its last octet does to it. */
struct leb128_case {
  const char *name;
  unsigned char octets[16];
  size_t size;
  enum dots_detail_leb128_reader_result result;
  uint64_t value; /* if result is DOTS_DETAIL_LEB128_READER_DONE */
};

static const struct leb128_case leb128_cases[] = {
    {"zero", {0x00}, 1, DOTS_DETAIL_LEB128_READER_DONE, 0},
    {"one-octet-max", {0x7F}, 1, DOTS_DETAIL_LEB128_READER_DONE, 0x7F},
    {"two-octets", {0x80, 0x01}, 2, DOTS_DETAIL_LEB128_READER_DONE, 0x80},
    {"three-octets",
     {0xE5, 0x8E, 0x26},
     3,
     DOTS_DETAIL_LEB128_READER_DONE,
     624485},
    {"zero-groups",
     {0x80, 0x80, 0x80, 0x01},
     4,
     DOTS_DETAIL_LEB128_READER_DONE,
     UINT64_C(1) << 21},
    {"bit-63",
     {0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01},
     10,
     DOTS_DETAIL_LEB128_READER_DONE,
     UINT64_C(1) << 63},
    {"max",
     {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x01},
     10,
     DOTS_DETAIL_LEB128_READER_DONE,
     UINT64_MAX},
    {"bit-64",
     {0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x02},
     10,
     DOTS_DETAIL_LEB128_READER_TOO_LARGE,
     0},
    {"tenth-octet-max",
     {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F},
     10,
     DOTS_DETAIL_LEB128_READER_TOO_LARGE,
     0},
    {"eleventh-octet",
     {0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01},
     11,
     DOTS_DETAIL_LEB128_READER_TOO_LARGE,
     0},
    {"zero-tail", {0x80, 0x00}, 2, DOTS_DETAIL_LEB128_READER_MALFORMED, 0},
    {"zero-tail-past-tenth",
     {0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x00},
     12,
     DOTS_DETAIL_LEB128_READER_MALFORMED,
     0},
    {"zero-tail-after-too-large",
     {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x82, 0x00},
     11,
     DOTS_DETAIL_LEB128_READER_MALFORMED,
     0}};

/* Reads a leb128 at offset 1000, octet by octet. */
TEST leb128_read(const struct leb128_case *test) {
  struct dots_detail_leb128_reader leb128 = DOTS_DETAIL_ZERO;
  size_t i;

  for (i = 0; i + 1 < test->size; ++i) {
    ASSERT_EQ(DOTS_DETAIL_LEB128_READER_MORE,
              dots_detail_leb128_read(&leb128, test->octets[i], 1000 + i));
  }
  ASSERT_EQ(test->result,
            dots_detail_leb128_read(&leb128, test->octets[i], 1000 + i));
  ASSERT_EQ(1000, leb128.offset);
  if (test->result == DOTS_DETAIL_LEB128_READER_DONE) {
    ASSERT_EQ(test->value, leb128.value);
  }
  PASS();
}

/* Writes the value of a well-formed leb128: the same octets. */
TEST leb128_write(const struct leb128_case *test) {
  unsigned char octets[10];

  ASSERT_EQ(test->size, dots_detail_leb128_write(test->value, octets));
  ASSERT_MEM_EQ(test->octets, octets, test->size);
  PASS();
}

/* A leb128 after a complete one starts anew. */
TEST leb128_in_a_row(void) {
  struct dots_detail_leb128_reader leb128 = DOTS_DETAIL_ZERO;

  ASSERT_EQ(DOTS_DETAIL_LEB128_READER_MORE,
            dots_detail_leb128_read(&leb128, 0x80, 0));
  ASSERT_EQ(DOTS_DETAIL_LEB128_READER_DONE,
            dots_detail_leb128_read(&leb128, 0x01, 1));
  ASSERT_EQ(DOTS_DETAIL_LEB128_READER_DONE,
            dots_detail_leb128_read(&leb128, 0x05, 2));
  ASSERT_EQ(2, leb128.offset);
  ASSERT_EQ(5, leb128.value);
  PASS();
}

SUITE(leb128) {
  size_t i;

  for (i = 0; i < sizeof leb128_cases / sizeof leb128_cases[0]; ++i) {
    greatest_set_test_suffix(leb128_cases[i].name);
    RUN_TEST1(leb128_read, &leb128_cases[i]);
  }
  RUN_TEST(leb128_in_a_row);
  for (i = 0; i < sizeof leb128_cases / sizeof leb128_cases[0]; ++i) {
    if (leb128_cases[i].result == DOTS_DETAIL_LEB128_READER_DONE) {
      greatest_set_test_suffix(leb128_cases[i].name);
      RUN_TEST1(leb128_write, &leb128_cases[i]);
    }
  }
}

/*
 * Reads a stream, in chunks of the given size, into a composer of
 * count blocks. Keeps the block at index watched after each frame, up
 * to 4 frames. Returns false if the reader gave an error or the
 * composer refused the blocks.
 */
static int compose(const unsigned char *stream, size_t size, size_t chunk,
                   unsigned char *blocks, size_t count, size_t watched,
                   unsigned char after[4], size_t *frames) {
  struct dots_reader reader;
  struct dots_composer composer;
  size_t at = 0;

  *frames = 0;
  dots_reader_init(&reader);
  while (at < size) {
    size_t end = at + chunk < size ? at + chunk : size;

    while (at < end) {
      struct dots_event event;
      size_t used = dots_reader_feed(&reader, stream + at, end - at, &event);

      if (event.type == DOTS_EVENT_ERROR) {
        return 0;
      }
      if (event.type == DOTS_EVENT_HEADER) {
        if (!dots_composer_init(&composer, &event.header, blocks, count)) {
          return 0;
        }
      } else {
        dots_composer_apply(&composer, &event);
      }
      if (event.type == DOTS_EVENT_END_OF_BLOCKS && *frames < 4) {
        after[*frames] = blocks[watched];
        ++*frames;
      }
      at += used;
    }
  }
  return 1;
}

/*
 * The example of Section 6 of dots/content.md, at cell (3, 0): a
 * block, another block, then a clear.
 */
TEST composer_example(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x10, 0x04,
      0x0A, 0x02, 0x03, 0x00, 0x01, 0xFF, 0xFE, 0x02, 0x03,
      0x00, 0x01, 0x39, 0xFE, 0x01, 0xFE, 0xFF};
  unsigned char blocks[64];
  unsigned char after[4];
  size_t frames;
  size_t chunk;

  for (chunk = 1; chunk <= sizeof stream; ++chunk) {
    ASSERT(
        compose(stream, sizeof stream, chunk, blocks, 64, 3, after, &frames));
    ASSERT_EQ(3, frames);
    ASSERT_EQ(0xFF, after[0]);
    ASSERT_EQ(0x39, after[1]);
    ASSERT_EQ(0x00, after[2]);
  }
  PASS();
}

/* A run of 3 blocks at (2, 1): the cells at indexes 18 to 20. */
TEST composer_run(void) {
  static const unsigned char stream[] = {
      0x64, 0x6F, 0x74, 0x73, 0x00, 0x03, 0x00, 0x10, 0x04, 0x0A,
      0x02, 0x02, 0x01, 0x03, 0x11, 0x22, 0x33, 0xFE, 0xFF};
  static const unsigned char expected[] = {0x00, 0x11, 0x22, 0x33, 0x00};
  unsigned char blocks[64];
  unsigned char after[4];
  size_t frames;
  size_t chunk;

  for (chunk = 1; chunk <= sizeof stream; ++chunk) {
    ASSERT(
        compose(stream, sizeof stream, chunk, blocks, 64, 0, after, &frames));
    ASSERT_MEM_EQ(expected, blocks + 17, sizeof expected);
  }
  PASS();
}

/* Too few blocks are refused, and left as they are. */
TEST composer_count(void) {
  struct dots_header header = DOTS_DETAIL_ZERO;
  struct dots_composer composer;
  unsigned char blocks[64];
  size_t i;

  memset(blocks, 0x55, sizeof blocks);
  header.dimensions.x = 16;
  header.dimensions.y = 4;
  ASSERT_FALSE(dots_composer_init(&composer, &header, blocks, 63));
  for (i = 0; i < 64; ++i) {
    ASSERT_EQ(0x55, blocks[i]);
  }
  ASSERT(dots_composer_init(&composer, &header, blocks, 64));
  ASSERT_EQ(0x00, blocks[63]);
  PASS();
}

/* Section 5 of dots/content.md: each bit, and its example 0x39. */
TEST braille(void) {
  static const uint32_t bits[8] = {0x2801, 0x2808, 0x2802, 0x2810,
                                   0x2804, 0x2820, 0x2840, 0x2880};
  unsigned n;

  ASSERT_EQ(0x2800, dots_braille(0x00));
  for (n = 0; n < 8; ++n) {
    ASSERT_EQ(bits[n], dots_braille((unsigned char)(1u << n)));
  }
  ASSERT_EQ(0x2835, dots_braille(0x39));
  ASSERT_EQ(0x28FF, dots_braille(0xFF));
  PASS();
}

SUITE(composer) {
  RUN_TEST(composer_example);
  RUN_TEST(composer_run);
  RUN_TEST(composer_count);
  RUN_TEST(braille);
}

GREATEST_MAIN_DEFS();

int main(int argc, char **argv) {
  GREATEST_MAIN_BEGIN();
  RUN_SUITE(reader);
  RUN_SUITE(writer);
  RUN_SUITE(leb128);
  RUN_SUITE(composer);
  GREATEST_MAIN_END();
}
