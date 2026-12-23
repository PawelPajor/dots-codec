/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/*
 * The reader, writer and composer of c99/dtan, built freestanding for
 * wasm32, with flat exports: scalars in, scalars out. Nothing is
 * allocated. One instance is one decoder, encoder or composer.
 */

#define DTAN_IMPLEMENTATION
#include "../../../c99/dtan/dtan.h"

#define EXPORT(name) __attribute__((export_name(#name)))

/* The port's own codes. */
#define DTAN_JS_UNSUPPORTED_BY_JS (-1)
#define DTAN_JS_OUT_OF_MEMORY (-2)

/* The largest value a JS number holds exactly: 2^53 - 1. */
#define DTAN_JS_MAX ((UINT64_C(1) << 53) - 1)

/* Where an event goes. */
#define DTAN_JS_TO_WRITER 0
#define DTAN_JS_TO_COMPOSER 1

#define DTAN_JS_INPUT_SIZE 65536
#define DTAN_JS_PAGE 65536

extern unsigned char __heap_base;

static unsigned char input[DTAN_JS_INPUT_SIZE];
static size_t input_size;
static size_t input_used;

static struct dtan_reader reader;
static struct dtan_event event;
static struct dtan_event failure;
static bool failed;

static struct dtan_writer writer;
static struct dtan_writer saved;
static unsigned char output[DTAN_WRITER_MAX];
static struct dtan_writer_result result;

static struct dtan_header header;
static struct dtan_composer composer;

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

EXPORT(dtan_js_spec_major) int dtan_js_spec_major(void) {
  return DTAN_SPEC_MAJOR;
}
EXPORT(dtan_js_spec_minor) int dtan_js_spec_minor(void) {
  return DTAN_SPEC_MINOR;
}

EXPORT(dtan_js_braille) uint32_t dtan_js_braille(unsigned char block) {
  return dtan_braille(block);
}

EXPORT(dtan_js_input) unsigned char *dtan_js_input(void) { return input; }

EXPORT(dtan_js_input_capacity) size_t dtan_js_input_capacity(void) {
  return DTAN_JS_INPUT_SIZE;
}

/* Reading. */

EXPORT(dtan_js_reader_init) void dtan_js_reader_init(void) {
  input_size = 0;
  input_used = 0;
  failed = false;
  dtan_reader_init(&reader);
}

/* Says that the first size octets of the input are the next piece. */
EXPORT(dtan_js_supply) void dtan_js_supply(size_t size) {
  input_size = size;
  input_used = 0;
}

/* Whether every value of the event that JS reads fits a JS number. */
static bool dtan_js_fits(void) {
  const struct dtan_header *h = &event.header;

  switch (event.type) {
  case DTAN_EVENT_HEADER:
    return h->version.major <= DTAN_JS_MAX && h->version.minor <= DTAN_JS_MAX &&
           h->version.update <= DTAN_JS_MAX && h->dimensions.x <= DTAN_JS_MAX &&
           h->dimensions.y <= DTAN_JS_MAX && h->frame_rate <= DTAN_JS_MAX;
  case DTAN_EVENT_RUN:
    return event.run.x <= DTAN_JS_MAX && event.run.y <= DTAN_JS_MAX;
  default:
    return true;
  }
}

/* Reads up to the next event: its type. A failure is final. */
EXPORT(dtan_js_next) int dtan_js_next(void) {
  if (failed) {
    event = failure;
  } else {
    input_used += dtan_reader_feed(&reader, input + input_used,
                                   input_size - input_used, &event);
    if (!dtan_js_fits()) {
      failure = event;
      failure.type = DTAN_EVENT_ERROR;
      failure.code = (enum dtan_code)DTAN_JS_UNSUPPORTED_BY_JS;
      failed = true;
      event = failure;
    }
  }
  return (int)event.type;
}

EXPORT(dtan_js_finish) int dtan_js_finish(void) {
  if (failed) {
    event = failure;
  } else {
    dtan_reader_finish(&reader, &event);
  }
  return (int)event.type;
}

EXPORT(dtan_js_code) int dtan_js_code(void) { return (int)event.code; }
EXPORT(dtan_js_offset) double dtan_js_offset(void) {
  return (double)event.offset;
}
EXPORT(dtan_js_clear) int dtan_js_clear(void) { return event.clear; }
EXPORT(dtan_js_major) double dtan_js_major(void) {
  return (double)event.header.version.major;
}
EXPORT(dtan_js_minor) double dtan_js_minor(void) {
  return (double)event.header.version.minor;
}
EXPORT(dtan_js_update) double dtan_js_update(void) {
  return (double)event.header.version.update;
}
EXPORT(dtan_js_columns) double dtan_js_columns(void) {
  return (double)event.header.dimensions.x;
}
EXPORT(dtan_js_rows) double dtan_js_rows(void) {
  return (double)event.header.dimensions.y;
}
EXPORT(dtan_js_frame_rate) double dtan_js_frame_rate(void) {
  return (double)event.header.frame_rate;
}
EXPORT(dtan_js_run_text) int dtan_js_run_text(void) { return event.run.text; }
EXPORT(dtan_js_run_x) double dtan_js_run_x(void) { return (double)event.run.x; }
EXPORT(dtan_js_run_y) double dtan_js_run_y(void) { return (double)event.run.y; }
/* Above 2^53, not exact: no run given whole is that long. */
EXPORT(dtan_js_run_count) double dtan_js_run_count(void) {
  return (double)event.run.count;
}
EXPORT(dtan_js_chunk) const unsigned char *dtan_js_chunk(void) {
  return event.chunk.octets;
}
EXPORT(dtan_js_chunk_size) size_t dtan_js_chunk_size(void) {
  return event.chunk.size;
}

/* Writing, and checking runs for the composer. */

EXPORT(dtan_js_writer_init) void dtan_js_writer_init(void) {
  dtan_writer_init(&writer);
}

/* Keeps the state of the writer, to go back to it. */
EXPORT(dtan_js_save) void dtan_js_save(void) { saved = writer; }
EXPORT(dtan_js_restore) void dtan_js_restore(void) { writer = saved; }

/* Gives an event to the writer or the composer: the writer's status. */
static int dtan_js_put(int to, const struct dtan_event *put) {
  if (to == DTAN_JS_TO_COMPOSER) {
    dtan_composer_apply(&composer, put);
    return DTAN_WRITER_OK;
  }
  result = dtan_writer_put(&writer, put, output, sizeof output);
  return (int)result.status;
}

/* JS gives only integers from 0 to 2^53 - 1. */
EXPORT(dtan_js_put_header)
int dtan_js_put_header(double major, double minor, double update,
                       double columns, double rows, double frame_rate) {
  struct dtan_event put = DTAN_DETAIL_ZERO;

  put.type = DTAN_EVENT_HEADER;
  put.header.version.major = (uint64_t)major;
  put.header.version.minor = (uint64_t)minor;
  put.header.version.update = (uint64_t)update;
  put.header.dimensions.x = (uint64_t)columns;
  put.header.dimensions.y = (uint64_t)rows;
  put.header.frame_rate = (uint64_t)frame_rate;
  header = put.header;
  return dtan_js_put(DTAN_JS_TO_WRITER, &put);
}

EXPORT(dtan_js_put_frame) int dtan_js_put_frame(int to, int clear) {
  struct dtan_event put = DTAN_DETAIL_ZERO;

  put.type = DTAN_EVENT_FRAME;
  put.clear = clear != 0;
  return dtan_js_put(to, &put);
}

EXPORT(dtan_js_put_run)
int dtan_js_put_run(int to, int text, double x, double y, double count) {
  struct dtan_event put = DTAN_DETAIL_ZERO;

  put.type = DTAN_EVENT_RUN;
  put.run.text = text != 0;
  put.run.x = (uint64_t)x;
  put.run.y = (uint64_t)y;
  put.run.count = (uint64_t)count;
  return dtan_js_put(to, &put);
}

/* Gives the first size octets of the input as a chunk. */
EXPORT(dtan_js_put_chunk) int dtan_js_put_chunk(int to, size_t size) {
  struct dtan_event put = DTAN_DETAIL_ZERO;

  put.type = DTAN_EVENT_CHUNK;
  put.chunk.octets = input;
  put.chunk.size = size;
  return dtan_js_put(to, &put);
}

/* Gives an event without members: the end of blocks, text or stream. */
EXPORT(dtan_js_put_end) int dtan_js_put_end(int to, int type) {
  struct dtan_event put = DTAN_DETAIL_ZERO;

  put.type = (enum dtan_event_type)type;
  return dtan_js_put(to, &put);
}

EXPORT(dtan_js_result_code) int dtan_js_result_code(void) {
  return (int)result.code;
}
EXPORT(dtan_js_result_octets) const unsigned char *dtan_js_result_octets(void) {
  return result.octets;
}
EXPORT(dtan_js_result_size) size_t dtan_js_result_size(void) {
  return result.size;
}

/* Composing. */

/*
 * Starts the composer with the header the writer took, its cells after
 * the static data, growing memory as needed: 0, or OUT_OF_MEMORY.
 */
EXPORT(dtan_js_composer_init) int dtan_js_composer_init(void) {
  uintptr_t base = (uintptr_t)&__heap_base;
  uint64_t count = header.dimensions.x * header.dimensions.y;
  uint64_t limit = (UINT64_C(1) << 32) - base;
  uint64_t end;
  size_t pages;

  if (count > limit / sizeof(struct dtan_cell)) {
    return DTAN_JS_OUT_OF_MEMORY;
  }
  end = base + count * sizeof(struct dtan_cell);
  pages = __builtin_wasm_memory_size(0);
  if (end > (uint64_t)pages * DTAN_JS_PAGE) {
    size_t more =
        (size_t)((end - (uint64_t)pages * DTAN_JS_PAGE + DTAN_JS_PAGE - 1) /
                 DTAN_JS_PAGE);

    if (__builtin_wasm_memory_grow(0, more) == (size_t)-1) {
      return DTAN_JS_OUT_OF_MEMORY;
    }
  }
  dtan_composer_init(&composer, &header, (struct dtan_cell *)base,
                     (size_t)count);
  return 0;
}

/* The character of cell index, or 0 if it has none. */
EXPORT(dtan_js_cell_character) uint32_t dtan_js_cell_character(size_t index) {
  return ((const struct dtan_cell *)&__heap_base)[index].character;
}

EXPORT(dtan_js_cell_block) int dtan_js_cell_block(size_t index) {
  return ((const struct dtan_cell *)&__heap_base)[index].block;
}
