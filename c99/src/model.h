/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file model.h
 * The model level.
 */

#ifndef DOTS_MODEL_H
#define DOTS_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "composer.h"
#include "events.h"
#include "reader.h"
#include "writer.h"

/**
 * @defgroup model Model
 *
 * Whole frames, one C type per ABNF rule, on top of the event level. A
 * source reads a header and then frames from an input, in memory from
 * an allocator. A sink writes a header and then frames to an output.
 * A stream is a header and frames over time: it has no type.
 *
 * @code
 * struct dots_mdl_allocator allocator = {malloc, free};
 * struct dots_mdl_input input = {dots_mdl_stdio_get, in};
 * struct dots_mdl_source source;
 * struct dots_header header;
 * struct dots_mdl_frame *frame;
 *
 * dots_mdl_open_source(&source, allocator, input, &header);
 * while (dots_mdl_get_frame(&source, &frame).status == DOTS_MDL_OK) {
 *   ... show frame ...
 *   dots_mdl_release_frame(&source, frame);
 * }
 * @endcode
 *
 * A frame to write can live anywhere, the stack included:
 *
 * @code
 * unsigned char text[] = "Hi";
 * struct dots_mdl_run hi = {{0, 0}, 2, text, NULL};
 * struct dots_mdl_frame frame = {true, {NULL}, {&hi}}; // clear, no blocks,
 * "Hi"
 *
 * dots_mdl_open_sink(&sink, output, &header);
 * dots_mdl_put_frame(&sink, &frame);
 * dots_mdl_close_sink(&sink); // end-of-stream
 * @endcode
 *
 * Every call but dots_mdl_release_frame and dots_mdl_compose returns a
 * result. Every status but DOTS_MDL_OK is final: each later call of the
 * source or sink gives it again.
 *
 * @{
 */

/** A run: its data, one octet per block or UTF-8 text. */
struct dots_mdl_run {
  struct dots_coordinates position;
  uint64_t count;
  unsigned char *data;       /**< count octets, or NULL if count is 0 */
  struct dots_mdl_run *next; /**< the next run of the layer, or NULL */
};

/** A block layer or a text layer: its end is the end of the list. */
struct dots_mdl_layer {
  struct dots_mdl_run *runs; /**< the first run, or NULL */
};

/** A frame. */
struct dots_mdl_frame {
  bool clear; /**< the frame starts with a clear */
  struct dots_mdl_layer blocks;
  struct dots_mdl_layer text;
};

/**
 * Where a source gets memory: functions with the signatures of malloc
 * and free, which it may be given. Every piece is allocated once and
 * never moves. free is given NULL too.
 */
struct dots_mdl_allocator {
  void *(*allocate)(size_t size);
  void (*free)(void *pointer);
};

/** The input has ended. */
#define DOTS_MDL_IO_END -1

/** The input or output failed. */
#define DOTS_MDL_IO_ERROR -2

/** Where a source gets its octets, one per call. */
struct dots_mdl_input {
  int (*get)(void *handle); /**< 0 to 255, DOTS_MDL_IO_END or _ERROR */
  void *handle;
};

/** Where a sink puts its octets, one per call. */
struct dots_mdl_output {
  int (*put)(int octet, void *handle); /**< 0, or DOTS_MDL_IO_ERROR */
  void *handle;
};

/**
 * fgetc as a dots_mdl_input get. Defined with DOTS_IMPLEMENTATION only
 * if DOTS_STDIO is defined too.
 *
 * @param handle a FILE *
 * @return the octet, DOTS_MDL_IO_END or DOTS_MDL_IO_ERROR
 */
int dots_mdl_stdio_get(void *handle);

/**
 * fputc as a dots_mdl_output put. Defined with DOTS_IMPLEMENTATION only
 * if DOTS_STDIO is defined too.
 *
 * @param octet the octet
 * @param handle a FILE *
 * @return 0, or DOTS_MDL_IO_ERROR
 */
int dots_mdl_stdio_put(int octet, void *handle);

/** What a call of a source or a sink did. */
enum dots_mdl_status {

  /** done: a header or frame given, or written */
  DOTS_MDL_OK,

  /** get_frame: the stream has ended */
  DOTS_MDL_END,

  /** a stream requirement: code */
  DOTS_MDL_ILL_FORMED,

  /** allocate gave NULL, or a count above SIZE_MAX */
  DOTS_MDL_NO_MEMORY,

  /** get or put gave DOTS_MDL_IO_ERROR */
  DOTS_MDL_IO_FAILED,

  /** get gave a value outside its contract */
  DOTS_MDL_BAD_INPUT,

  /** a call after close_sink */
  DOTS_MDL_OUT_OF_ORDER
};

/** The result of a call of a source or a sink. */
struct dots_mdl_result {
  enum dots_mdl_status status;
  enum dots_code code; /**< if ILL_FORMED */
  uint64_t offset;     /**< if ILL_FORMED from a source */
};

/** No octet held: the reader has used the last octet from the input. */
#define DOTS_DETAIL_MDL_NO_OCTET -1

/** The state of a source: private, it may change at any time. */
struct dots_detail_mdl_source_prv {
  struct dots_evt_reader reader;
  struct dots_mdl_allocator allocator;
  struct dots_mdl_input input;
  int octet; /**< got, not yet used by the reader, or DOTS_DETAIL_MDL_NO_OCTET
              */
  struct dots_mdl_result result; /**< OK, or the final result */
};

/** A source: reads frames. */
struct dots_mdl_source {
  struct dots_detail_mdl_source_prv prv; /**< private */
};

/** The state of a sink: private, it may change at any time. */
struct dots_detail_mdl_sink_prv {
  struct dots_evt_writer writer;
  struct dots_mdl_output output;
  struct dots_mdl_result result; /**< OK, or the final result */
};

/** A sink: writes frames. */
struct dots_mdl_sink {
  struct dots_detail_mdl_sink_prv prv; /**< private */
};

/**
 * Starts reading a stream, up to its header. It needs no close.
 *
 * @param source the source
 * @param allocator where its frames get memory
 * @param input where it gets octets
 * @param[out] header the header, on DOTS_MDL_OK
 * @return the result: ILL_FORMED with the reader's code and offset
 */
struct dots_mdl_result dots_mdl_open_source(struct dots_mdl_source *source,
                                            struct dots_mdl_allocator allocator,
                                            struct dots_mdl_input input,
                                            struct dots_header *header);

/**
 * Reads the next frame, with every run. On DOTS_MDL_OK the caller owns
 * the frame and releases it with dots_mdl_release_frame. On any other
 * status there is no frame: the source frees what it had allocated.
 *
 * @param source the source
 * @param[out] frame the frame, or NULL
 * @return the result: END after the end of the stream
 */
struct dots_mdl_result dots_mdl_get_frame(struct dots_mdl_source *source,
                                          struct dots_mdl_frame **frame);

/**
 * Frees a frame that dots_mdl_get_frame gave.
 *
 * @param source the source that gave it
 * @param frame the frame, or NULL
 */
void dots_mdl_release_frame(struct dots_mdl_source *source,
                            struct dots_mdl_frame *frame);

/**
 * Starts writing a stream, with its header.
 *
 * @param sink the sink
 * @param output where it puts octets
 * @param header the header
 * @return the result: ILL_FORMED with the writer's code
 */
struct dots_mdl_result dots_mdl_open_sink(struct dots_mdl_sink *sink,
                                          struct dots_mdl_output output,
                                          const struct dots_header *header);

/**
 * Writes a frame, giving it to the event writer event by event. A
 * refused event may leave the frame partly written.
 *
 * @param sink the sink
 * @param frame the frame
 * @return the result: ILL_FORMED with the writer's code
 */
struct dots_mdl_result dots_mdl_put_frame(struct dots_mdl_sink *sink,
                                          const struct dots_mdl_frame *frame);

/**
 * Ends the stream: writes end-of-stream. Every later call gives
 * DOTS_MDL_OUT_OF_ORDER.
 *
 * @param sink the sink
 * @return the result
 */
struct dots_mdl_result dots_mdl_close_sink(struct dots_mdl_sink *sink);

/**
 * Applies a frame to the state of the grid: replays it, in stream
 * order, to the composer, whose cells the caller keeps across frames.
 *
 * @param composer the composer, started with the header of the stream
 * @param frame a frame of the stream
 */
void dots_mdl_compose(struct dots_evt_composer *composer,
                      const struct dots_mdl_frame *frame);

/** @} */

#endif /* DOTS_MODEL_H */
