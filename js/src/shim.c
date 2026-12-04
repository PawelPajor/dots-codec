/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/*
 * The event level of c99, built freestanding for wasm32, with flat
 * exports: scalars in, scalars out. Nothing is allocated. One instance
 * is one decoder, encoder or composer.
 */

#define DOTS_IMPLEMENTATION
#include "../../c99/dots.h"

#define EXPORT(name) __attribute__((export_name(#name)))

/* The port's own codes. */
#define DOTS_JS_UNSUPPORTED_BY_JS (-1)
#define DOTS_JS_OUT_OF_MEMORY (-2)

/* The largest value a JS number holds exactly: 2^53 - 1. */
#define DOTS_JS_MAX ((UINT64_C(1) << 53) - 1)

/* Where an event goes. */
#define DOTS_JS_TO_WRITER 0
#define DOTS_JS_TO_COMPOSER 1

#define DOTS_JS_INPUT_SIZE 65536
#define DOTS_JS_PAGE 65536

extern unsigned char __heap_base;

static unsigned char input[DOTS_JS_INPUT_SIZE];
static size_t input_size;
static size_t input_used;

static struct dots_evt_reader reader;
static struct dots_evt_event event;
static struct dots_evt_event failure;
static bool failed;

static struct dots_evt_writer writer;
static struct dots_evt_writer saved;
static unsigned char output[DOTS_EVT_WRITER_MAX];
static struct dots_evt_writer_result result;

static struct dots_header header;
static struct dots_evt_composer composer;

/*
 * The 128-bit multiply clang calls for a 64-bit multiply with overflow,
 * normally from compiler-rt. Only the low 128 bits are kept.
 */
__int128 __multi3(__int128 a, __int128 b) {
  unsigned __int128 ua = (unsigned __int128)a;
  unsigned __int128 ub = (unsigned __int128)b;
  uint64_t a_lo = (uint64_t)ua;
  uint64_t a_hi = (uint64_t)(ua >> 64);
  uint64_t b_lo = (uint64_t)ub;
  uint64_t b_hi = (uint64_t)(ub >> 64);
  uint64_t a0 = a_lo & 0xFFFFFFFFu;
  uint64_t a1 = a_lo >> 32;
  uint64_t b0 = b_lo & 0xFFFFFFFFu;
  uint64_t b1 = b_lo >> 32;
  uint64_t p00 = a0 * b0;
  uint64_t p01 = a0 * b1;
  uint64_t p10 = a1 * b0;
  uint64_t p11 = a1 * b1;
  uint64_t middle = (p00 >> 32) + (p01 & 0xFFFFFFFFu) + (p10 & 0xFFFFFFFFu);
  uint64_t lo = (p00 & 0xFFFFFFFFu) | (middle << 32);
  uint64_t hi = p11 + (p01 >> 32) + (p10 >> 32) + (middle >> 32);

  hi += a_hi * b_lo + a_lo * b_hi;
  return (__int128)(((unsigned __int128)hi << 64) | lo);
}

EXPORT(dots_js_spec_major) int dots_js_spec_major(void) {
  return DOTS_SPEC_MAJOR;
}
EXPORT(dots_js_spec_minor) int dots_js_spec_minor(void) {
  return DOTS_SPEC_MINOR;
}

EXPORT(dots_js_braille) uint32_t dots_js_braille(unsigned char block) {
  return dots_braille(block);
}

EXPORT(dots_js_input) unsigned char *dots_js_input(void) { return input; }

EXPORT(dots_js_input_capacity) size_t dots_js_input_capacity(void) {
  return DOTS_JS_INPUT_SIZE;
}

/* Reading. */

EXPORT(dots_js_reader_init) void dots_js_reader_init(void) {
  input_size = 0;
  input_used = 0;
  failed = false;
  dots_evt_reader_init(&reader);
}

/* Says that the first size octets of the input are the next piece. */
EXPORT(dots_js_supply) void dots_js_supply(size_t size) {
  input_size = size;
  input_used = 0;
}

/* Whether every value of the event that JS reads fits a JS number. */
static bool dots_js_fits(void) {
  const struct dots_header *h = &event.header;

  switch (event.type) {
  case DOTS_EVT_EVENT_HEADER:
    return h->version.major <= DOTS_JS_MAX && h->version.minor <= DOTS_JS_MAX &&
           h->version.update <= DOTS_JS_MAX && h->dimensions.x <= DOTS_JS_MAX &&
           h->dimensions.y <= DOTS_JS_MAX && h->frame_rate <= DOTS_JS_MAX;
  case DOTS_EVT_EVENT_RUN:
    return event.run.x <= DOTS_JS_MAX && event.run.y <= DOTS_JS_MAX;
  default:
    return true;
  }
}

/* Reads up to the next event: its type. A failure is final. */
EXPORT(dots_js_next) int dots_js_next(void) {
  if (failed) {
    event = failure;
  } else {
    input_used += dots_evt_reader_feed(&reader, input + input_used,
                                       input_size - input_used, &event);
    if (!dots_js_fits()) {
      failure = event;
      failure.type = DOTS_EVT_EVENT_ERROR;
      failure.code = (enum dots_code)DOTS_JS_UNSUPPORTED_BY_JS;
      failed = true;
      event = failure;
    }
  }
  return (int)event.type;
}

EXPORT(dots_js_finish) int dots_js_finish(void) {
  if (failed) {
    event = failure;
  } else {
    dots_evt_reader_finish(&reader, &event);
  }
  return (int)event.type;
}

EXPORT(dots_js_code) int dots_js_code(void) { return (int)event.code; }
EXPORT(dots_js_offset) double dots_js_offset(void) {
  return (double)event.offset;
}
EXPORT(dots_js_clear) int dots_js_clear(void) { return event.clear; }
EXPORT(dots_js_major) double dots_js_major(void) {
  return (double)event.header.version.major;
}
EXPORT(dots_js_minor) double dots_js_minor(void) {
  return (double)event.header.version.minor;
}
EXPORT(dots_js_update) double dots_js_update(void) {
  return (double)event.header.version.update;
}
EXPORT(dots_js_contains_text) int dots_js_contains_text(void) {
  return (int)(event.header.flags & 1);
}
EXPORT(dots_js_columns) double dots_js_columns(void) {
  return (double)event.header.dimensions.x;
}
EXPORT(dots_js_rows) double dots_js_rows(void) {
  return (double)event.header.dimensions.y;
}
EXPORT(dots_js_frame_rate) double dots_js_frame_rate(void) {
  return (double)event.header.frame_rate;
}
EXPORT(dots_js_run_text) int dots_js_run_text(void) { return event.run.text; }
EXPORT(dots_js_run_x) double dots_js_run_x(void) { return (double)event.run.x; }
EXPORT(dots_js_run_y) double dots_js_run_y(void) { return (double)event.run.y; }
EXPORT(dots_js_chunk) const unsigned char *dots_js_chunk(void) {
  return event.chunk.octets;
}
EXPORT(dots_js_chunk_size) size_t dots_js_chunk_size(void) {
  return event.chunk.size;
}

/* Writing, and checking frames for the composer. */

EXPORT(dots_js_writer_init) void dots_js_writer_init(void) {
  dots_evt_writer_init(&writer);
}

/* Keeps the state of the writer, to go back to it. */
EXPORT(dots_js_save) void dots_js_save(void) { saved = writer; }
EXPORT(dots_js_restore) void dots_js_restore(void) { writer = saved; }

/* Gives an event to the writer or the composer: the writer's status. */
static int dots_js_put(int to, const struct dots_evt_event *put) {
  if (to == DOTS_JS_TO_COMPOSER) {
    dots_evt_composer_apply(&composer, put);
    return DOTS_EVT_WRITER_OK;
  }
  result = dots_evt_writer_put(&writer, put, output, sizeof output);
  return (int)result.status;
}

/* JS gives only integers from 0 to 2^53 - 1. */
EXPORT(dots_js_put_header)
int dots_js_put_header(double major, double minor, double update,
                       int contains_text, double columns, double rows,
                       double frame_rate) {
  struct dots_evt_event put = DOTS_DETAIL_ZERO;

  put.type = DOTS_EVT_EVENT_HEADER;
  put.header.version.major = (uint64_t)major;
  put.header.version.minor = (uint64_t)minor;
  put.header.version.update = (uint64_t)update;
  put.header.flags = contains_text ? 1 : 0;
  put.header.dimensions.x = (uint64_t)columns;
  put.header.dimensions.y = (uint64_t)rows;
  put.header.frame_rate = (uint64_t)frame_rate;
  header = put.header;
  return dots_js_put(DOTS_JS_TO_WRITER, &put);
}

EXPORT(dots_js_put_frame) int dots_js_put_frame(int to, int clear) {
  struct dots_evt_event put = DOTS_DETAIL_ZERO;

  put.type = DOTS_EVT_EVENT_FRAME;
  put.clear = clear != 0;
  return dots_js_put(to, &put);
}

EXPORT(dots_js_put_run)
int dots_js_put_run(int to, int text, double x, double y, double count) {
  struct dots_evt_event put = DOTS_DETAIL_ZERO;

  put.type = DOTS_EVT_EVENT_RUN;
  put.run.text = text != 0;
  put.run.x = (uint64_t)x;
  put.run.y = (uint64_t)y;
  put.run.count = (uint64_t)count;
  return dots_js_put(to, &put);
}

/* Gives the first size octets of the input as a chunk. */
EXPORT(dots_js_put_chunk) int dots_js_put_chunk(int to, size_t size) {
  struct dots_evt_event put = DOTS_DETAIL_ZERO;

  put.type = DOTS_EVT_EVENT_CHUNK;
  put.chunk.octets = input;
  put.chunk.size = size;
  return dots_js_put(to, &put);
}

/* Gives an event without members: the end of blocks, text or stream. */
EXPORT(dots_js_put_end) int dots_js_put_end(int to, int type) {
  struct dots_evt_event put = DOTS_DETAIL_ZERO;

  put.type = (enum dots_evt_event_type)type;
  return dots_js_put(to, &put);
}

EXPORT(dots_js_result_code) int dots_js_result_code(void) {
  return (int)result.code;
}
EXPORT(dots_js_result_octets) const unsigned char *dots_js_result_octets(void) {
  return result.octets;
}
EXPORT(dots_js_result_size) size_t dots_js_result_size(void) {
  return result.size;
}

/* Composing. */

/*
 * Starts the composer with the header the writer took, its cells after
 * the static data, growing memory as needed: 0, or OUT_OF_MEMORY.
 */
EXPORT(dots_js_composer_init) int dots_js_composer_init(void) {
  uintptr_t base = (uintptr_t)&__heap_base;
  uint64_t count = header.dimensions.x * header.dimensions.y;
  uint64_t limit = (UINT64_C(1) << 32) - base;
  uint64_t end;
  size_t pages;

  if (count > limit / sizeof(struct dots_cell)) {
    return DOTS_JS_OUT_OF_MEMORY;
  }
  end = base + count * sizeof(struct dots_cell);
  pages = __builtin_wasm_memory_size(0);
  if (end > (uint64_t)pages * DOTS_JS_PAGE) {
    size_t more =
        (size_t)((end - (uint64_t)pages * DOTS_JS_PAGE + DOTS_JS_PAGE - 1) /
                 DOTS_JS_PAGE);

    if (__builtin_wasm_memory_grow(0, more) == (size_t)-1) {
      return DOTS_JS_OUT_OF_MEMORY;
    }
  }
  dots_evt_composer_init(&composer, &header, (struct dots_cell *)base,
                         (size_t)count);
  return 0;
}

/* The character of cell index, or 0 if it has none. */
EXPORT(dots_js_cell_character) uint32_t dots_js_cell_character(size_t index) {
  return ((const struct dots_cell *)&__heap_base)[index].character;
}

EXPORT(dots_js_cell_block) int dots_js_cell_block(size_t index) {
  return ((const struct dots_cell *)&__heap_base)[index].block;
}
