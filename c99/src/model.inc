/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file model.inc
 * The model level.
 */

#ifndef DOTS_MODEL_INC
#define DOTS_MODEL_INC

#include "model.h"

#ifdef DOTS_STDIO
#include <stdio.h>

int dots_mdl_stdio_get(void *handle) {
  FILE *file = (FILE *)handle;
  int c = fgetc(file);

  if (c == EOF) {
    return ferror(file) ? DOTS_MDL_IO_ERROR : DOTS_MDL_IO_END;
  }
  return c;
}

int dots_mdl_stdio_put(int octet, void *handle) {
  return fputc(octet, (FILE *)handle) == EOF ? DOTS_MDL_IO_ERROR : 0;
}
#endif /* DOTS_STDIO */

/**
 * A result with a status only.
 *
 * @param status the status
 * @return the result
 */
static struct dots_mdl_result
dots_detail_mdl_result(enum dots_mdl_status status) {
  struct dots_mdl_result result = DOTS_DETAIL_ZERO;

  result.status = status;
  return result;
}

/**
 * Reads the next event, getting octets from the input as the reader
 * needs them.
 *
 * @param prv the source's state
 * @param[out] event the event, on DOTS_MDL_OK: never an error
 * @return the result: ILL_FORMED for an error of the reader
 */
static struct dots_mdl_result
dots_detail_mdl_next(struct dots_detail_mdl_source_prv *prv,
                     struct dots_evt_event *event) {
  struct dots_mdl_result result = dots_detail_mdl_result(DOTS_MDL_OK);

  do {
    if (prv->octet == DOTS_DETAIL_MDL_NO_OCTET) {
      int got = prv->input.get(prv->input.handle);

      if (got == DOTS_MDL_IO_END) {
        dots_evt_reader_finish(&prv->reader, event);
        break;
      }
      if (got == DOTS_MDL_IO_ERROR) {
        result.status = DOTS_MDL_IO_FAILED;
        return result;
      }
      if (got < 0 || got > 0xFF) {
        result.status = DOTS_MDL_BAD_INPUT;
        return result;
      }
      prv->octet = got;
    }
    {
      unsigned char octet = (unsigned char)prv->octet;

      if (dots_evt_reader_feed(&prv->reader, &octet, 1, event) == 1) {
        prv->octet = DOTS_DETAIL_MDL_NO_OCTET;
      }
    }
  } while (event->type == DOTS_EVT_EVENT_NONE);
  if (event->type == DOTS_EVT_EVENT_ERROR) {
    result.status = DOTS_MDL_ILL_FORMED;
    result.code = event->code;
    result.offset = event->offset;
  }
  return result;
}

/**
 * Frees the runs of a list.
 *
 * @param run the first run, or NULL
 * @param release the free of the allocator
 */
static void dots_detail_mdl_release_runs(struct dots_mdl_run *run,
                                         void (*release)(void *)) {
  while (run != NULL) {
    struct dots_mdl_run *next = run->next;

    release(run->data);
    release(run);
    run = next;
  }
}

/**
 * Allocates a run, from its count alone: the reader checks its data
 * against its row (DEC-5) as the data arrives.
 *
 * @param prv the source's state
 * @param head the start of the run
 * @param[out] run the run, its data not yet read
 * @return the result: NO_MEMORY or OK
 */
static struct dots_mdl_result
dots_detail_mdl_new_run(struct dots_detail_mdl_source_prv *prv,
                        const struct dots_evt_run *head,
                        struct dots_mdl_run **run) {
  uint64_t count = head->count;
  struct dots_mdl_run *made;

  if ((uint64_t)(size_t)count != count) {
    return dots_detail_mdl_result(DOTS_MDL_NO_MEMORY);
  }
  made = (struct dots_mdl_run *)prv->allocator.allocate(sizeof *made);
  if (made == NULL) {
    return dots_detail_mdl_result(DOTS_MDL_NO_MEMORY);
  }
  made->position.x = head->x;
  made->position.y = head->y;
  made->count = count;
  made->data = NULL;
  made->next = NULL;
  if (count > 0) {
    made->data = (unsigned char *)prv->allocator.allocate((size_t)count);
    if (made->data == NULL) {
      prv->allocator.free(made);
      return dots_detail_mdl_result(DOTS_MDL_NO_MEMORY);
    }
  }
  *run = made;
  return dots_detail_mdl_result(DOTS_MDL_OK);
}

/**
 * Sets every member of a frame.
 *
 * @param frame the frame
 * @param clear the frame starts with a clear
 * @param block_runs the first run of the block layer, or NULL
 * @param text_runs the first run of the text layer, or NULL
 */
static void dots_detail_mdl_init_frame(struct dots_mdl_frame *frame, bool clear,
                                       struct dots_mdl_run *block_runs,
                                       struct dots_mdl_run *text_runs) {
  frame->clear = clear;
  frame->blocks.runs = block_runs;
  frame->text.runs = text_runs;
}

/**
 * Reads a frame after its start, up to its end of text.
 *
 * @param prv the source's state
 * @param clear the frame starts with a clear
 * @param[out] frame the frame, on DOTS_MDL_OK
 * @return the result: on any status but OK, nothing is left allocated
 */
static struct dots_mdl_result
dots_detail_mdl_read_frame(struct dots_detail_mdl_source_prv *prv, bool clear,
                           struct dots_mdl_frame **frame) {
  struct dots_mdl_frame *made =
      (struct dots_mdl_frame *)prv->allocator.allocate(sizeof *made);
  struct dots_mdl_run **tail;
  struct dots_mdl_run *run = NULL; /* the run read */
  size_t filled = 0;
  struct dots_evt_event event;
  struct dots_mdl_result result;

  if (made == NULL) {
    return dots_detail_mdl_result(DOTS_MDL_NO_MEMORY);
  }
  dots_detail_mdl_init_frame(made, clear, NULL, NULL);
  tail = &made->blocks.runs;
  for (;;) {
    result = dots_detail_mdl_next(prv, &event);
    if (result.status != DOTS_MDL_OK) {
      break;
    }
    if (event.type == DOTS_EVT_EVENT_END_OF_TEXT) {
      *frame = made;
      return result;
    }
    if (event.type == DOTS_EVT_EVENT_END_OF_BLOCKS) {
      tail = &made->text.runs;
    } else if (event.type == DOTS_EVT_EVENT_RUN) {
      result = dots_detail_mdl_new_run(prv, &event.run, &run);
      if (result.status != DOTS_MDL_OK) {
        break;
      }
      *tail = run;
      tail = &run->next;
      filled = 0;
    } else if (event.type == DOTS_EVT_EVENT_CHUNK) {
      size_t i;

      for (i = 0; i < event.chunk.size; ++i) {
        run->data[filled + i] = event.chunk.octets[i];
      }
      filled += event.chunk.size;
    }
  }
  dots_detail_mdl_release_runs(made->blocks.runs, prv->allocator.free);
  dots_detail_mdl_release_runs(made->text.runs, prv->allocator.free);
  prv->allocator.free(made);
  return result;
}

struct dots_mdl_result dots_mdl_open_source(struct dots_mdl_source *source,
                                            struct dots_mdl_allocator allocator,
                                            struct dots_mdl_input input,
                                            struct dots_header *header) {
  struct dots_detail_mdl_source_prv *prv = &source->prv;
  struct dots_evt_event event;

  dots_evt_reader_init(&prv->reader);
  prv->allocator = allocator;
  prv->input = input;
  prv->octet = DOTS_DETAIL_MDL_NO_OCTET;
  prv->result = dots_detail_mdl_next(prv, &event);
  if (prv->result.status != DOTS_MDL_OK) {
    return prv->result;
  }
  *header = event.header; /* the reader gives the header or an error first */
  return prv->result;
}

struct dots_mdl_result dots_mdl_get_frame(struct dots_mdl_source *source,
                                          struct dots_mdl_frame **frame) {
  struct dots_detail_mdl_source_prv *prv = &source->prv;
  struct dots_evt_event event;
  struct dots_mdl_result result;

  *frame = NULL;
  if (prv->result.status != DOTS_MDL_OK) {
    return prv->result;
  }
  result = dots_detail_mdl_next(prv, &event);
  if (result.status == DOTS_MDL_OK) {
    if (event.type == DOTS_EVT_EVENT_END_OF_STREAM) {
      result.status = DOTS_MDL_END;
    } else { /* the start of a frame */
      result = dots_detail_mdl_read_frame(prv, event.clear, frame);
    }
  }
  prv->result = result.status == DOTS_MDL_OK ? prv->result : result;
  return result;
}

void dots_mdl_release_frame(struct dots_mdl_source *source,
                            struct dots_mdl_frame *frame) {
  void (*release)(void *) = source->prv.allocator.free;

  if (frame == NULL) {
    return;
  }
  dots_detail_mdl_release_runs(frame->blocks.runs, release);
  dots_detail_mdl_release_runs(frame->text.runs, release);
  release(frame);
}

/**
 * Writes an event and puts its octets.
 *
 * @param prv the sink's state
 * @param event the event
 * @return the result: ILL_FORMED with the writer's code
 */
static struct dots_mdl_result
dots_detail_mdl_put(struct dots_detail_mdl_sink_prv *prv,
                    const struct dots_evt_event *event) {
  unsigned char out[DOTS_EVT_WRITER_MAX];
  struct dots_evt_writer_result written =
      dots_evt_writer_put(&prv->writer, event, out, sizeof out);
  struct dots_mdl_result result = dots_detail_mdl_result(DOTS_MDL_OK);
  size_t i;

  if (written.status == DOTS_EVT_WRITER_ILL_FORMED) {
    result.status = DOTS_MDL_ILL_FORMED;
    result.code = written.code;
    return result;
  }
  if (written.status != DOTS_EVT_WRITER_OK) {
    /* not reached: events in order, each run's data in one chunk */
    result.status = DOTS_MDL_OUT_OF_ORDER;
    return result;
  }
  for (i = 0; i < written.size; ++i) {
    if (prv->output.put(written.octets[i], prv->output.handle) != 0) {
      result.status = DOTS_MDL_IO_FAILED;
      return result;
    }
  }
  return result;
}

/**
 * Writes the runs of a layer, then its end.
 *
 * @param prv the sink's state
 * @param run the first run, or NULL
 * @param text true for the text layer, false for the block layer
 * @return the result
 */
static struct dots_mdl_result
dots_detail_mdl_put_layer(struct dots_detail_mdl_sink_prv *prv,
                          const struct dots_mdl_run *run, bool text) {
  struct dots_evt_event event = DOTS_DETAIL_ZERO;
  struct dots_mdl_result result = dots_detail_mdl_result(DOTS_MDL_OK);

  for (; run != NULL && result.status == DOTS_MDL_OK; run = run->next) {
    event.type = DOTS_EVT_EVENT_RUN;
    event.run.text = text;
    event.run.x = run->position.x;
    event.run.y = run->position.y;
    event.run.count = run->count;
    result = dots_detail_mdl_put(prv, &event);
    if (result.status == DOTS_MDL_OK && run->count > 0) {
      event.type = DOTS_EVT_EVENT_CHUNK;
      event.chunk.octets = run->data;
      event.chunk.size = (size_t)run->count; /* its data is in memory */
      result = dots_detail_mdl_put(prv, &event);
    }
  }
  if (result.status == DOTS_MDL_OK) {
    event.type =
        text ? DOTS_EVT_EVENT_END_OF_TEXT : DOTS_EVT_EVENT_END_OF_BLOCKS;
    result = dots_detail_mdl_put(prv, &event);
  }
  return result;
}

struct dots_mdl_result dots_mdl_open_sink(struct dots_mdl_sink *sink,
                                          struct dots_mdl_output output,
                                          const struct dots_header *header) {
  struct dots_detail_mdl_sink_prv *prv = &sink->prv;
  struct dots_evt_event event = DOTS_DETAIL_ZERO;

  dots_evt_writer_init(&prv->writer);
  prv->output = output;
  event.type = DOTS_EVT_EVENT_HEADER;
  event.header = *header;
  prv->result = dots_detail_mdl_put(prv, &event);
  return prv->result;
}

struct dots_mdl_result dots_mdl_put_frame(struct dots_mdl_sink *sink,
                                          const struct dots_mdl_frame *frame) {
  struct dots_detail_mdl_sink_prv *prv = &sink->prv;
  struct dots_evt_event event = DOTS_DETAIL_ZERO;
  struct dots_mdl_result result;

  if (prv->result.status != DOTS_MDL_OK) {
    return prv->result;
  }
  event.type = DOTS_EVT_EVENT_FRAME;
  event.clear = frame->clear;
  result = dots_detail_mdl_put(prv, &event);
  if (result.status == DOTS_MDL_OK) {
    result = dots_detail_mdl_put_layer(prv, frame->blocks.runs, false);
  }
  if (result.status == DOTS_MDL_OK) {
    result = dots_detail_mdl_put_layer(prv, frame->text.runs, true);
  }
  prv->result = result;
  return result;
}

struct dots_mdl_result dots_mdl_close_sink(struct dots_mdl_sink *sink) {
  struct dots_detail_mdl_sink_prv *prv = &sink->prv;
  struct dots_evt_event event = DOTS_DETAIL_ZERO;
  struct dots_mdl_result result;

  if (prv->result.status != DOTS_MDL_OK) {
    return prv->result;
  }
  event.type = DOTS_EVT_EVENT_END_OF_STREAM;
  result = dots_detail_mdl_put(prv, &event);
  prv->result = result.status == DOTS_MDL_OK
                    ? dots_detail_mdl_result(DOTS_MDL_OUT_OF_ORDER)
                    : result;
  return result;
}

/**
 * Replays the runs of a layer, then its end, to a composer.
 *
 * @param composer the composer
 * @param run the first run, or NULL
 * @param text true for the text layer, false for the block layer
 */
static void dots_detail_mdl_compose_layer(struct dots_evt_composer *composer,
                                          const struct dots_mdl_run *run,
                                          bool text) {
  struct dots_evt_event event = DOTS_DETAIL_ZERO;

  for (; run != NULL; run = run->next) {
    event.type = DOTS_EVT_EVENT_RUN;
    event.run.text = text;
    event.run.x = run->position.x;
    event.run.y = run->position.y;
    event.run.count = run->count;
    dots_evt_composer_apply(composer, &event);
    if (run->count > 0) {
      event.type = DOTS_EVT_EVENT_CHUNK;
      event.chunk.octets = run->data;
      event.chunk.size = (size_t)run->count; /* its data is in memory */
      dots_evt_composer_apply(composer, &event);
    }
  }
  event.type = text ? DOTS_EVT_EVENT_END_OF_TEXT : DOTS_EVT_EVENT_END_OF_BLOCKS;
  dots_evt_composer_apply(composer, &event);
}

void dots_mdl_compose(struct dots_evt_composer *composer,
                      const struct dots_mdl_frame *frame) {
  struct dots_evt_event event = DOTS_DETAIL_ZERO;

  event.type = DOTS_EVT_EVENT_FRAME;
  event.clear = frame->clear;
  dots_evt_composer_apply(composer, &event);
  dots_detail_mdl_compose_layer(composer, frame->blocks.runs, false);
  dots_detail_mdl_compose_layer(composer, frame->text.runs, true);
}

#endif /* DOTS_MODEL_INC */
