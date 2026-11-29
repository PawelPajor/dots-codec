/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file composer.inc
 * The composer.
 */

#ifndef DOTS_COMPOSER_INC
#define DOTS_COMPOSER_INC

#include "composer.h"
#include "utf8.inc"

/**
 * Gives every cell the initial state: the block 0x00 and no character.
 *
 * @param prv the composer's state
 */
static void dots_detail_evt_clear(struct dots_detail_evt_composer_prv *prv) {
  static const struct dots_cell initial = DOTS_DETAIL_ZERO;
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
dots_detail_evt_compose_blocks(struct dots_detail_evt_composer_prv *prv,
                               const struct dots_evt_chunk *chunk) {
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
dots_detail_evt_compose_text(struct dots_detail_evt_composer_prv *prv,
                             const struct dots_evt_chunk *chunk) {
  size_t i = 0;

  while (i < chunk->size && prv->next < prv->columns * prv->rows) {
    unsigned length = dots_detail_evt_utf8_length(chunk->octets[i]);

    if (length == 0 || length > chunk->size - i) {
      return; /* not a chunk of the reader */
    }
    prv->cells[prv->next].character =
        dots_detail_evt_utf8_decode(chunk->octets + i, length);
    ++prv->next;
    i += length;
  }
}

bool dots_evt_composer_init(struct dots_evt_composer *composer,
                            const struct dots_header *header,
                            struct dots_cell *cells, size_t count) {
  struct dots_detail_evt_composer_prv *prv = &composer->prv;

  if (header->dimensions.x * header->dimensions.y > count) {
    return false;
  }
  prv->cells = cells;
  prv->columns = (size_t)header->dimensions.x;
  prv->rows = (size_t)header->dimensions.y;
  prv->next = 0;
  prv->text = false;
  dots_detail_evt_clear(prv);
  return true;
}

void dots_evt_composer_apply(struct dots_evt_composer *composer,
                             const struct dots_evt_event *event) {
  struct dots_detail_evt_composer_prv *prv = &composer->prv;

  switch (event->type) {
  case DOTS_EVT_EVENT_FRAME:
    if (event->clear) {
      dots_detail_evt_clear(prv);
    }
    break;
  case DOTS_EVT_EVENT_RUN:
    prv->text = event->run.text;
    if (event->run.x < prv->columns && event->run.y < prv->rows) {
      prv->next = (size_t)event->run.y * prv->columns + (size_t)event->run.x;
    } else {
      prv->next = prv->columns * prv->rows; /* nothing to set */
    }
    break;
  case DOTS_EVT_EVENT_CHUNK:
    if (prv->text) {
      dots_detail_evt_compose_text(prv, &event->chunk);
    } else {
      dots_detail_evt_compose_blocks(prv, &event->chunk);
    }
    break;
  case DOTS_EVT_EVENT_NONE:
  case DOTS_EVT_EVENT_HEADER:
  case DOTS_EVT_EVENT_END_OF_BLOCKS:
  case DOTS_EVT_EVENT_END_OF_TEXT:
  case DOTS_EVT_EVENT_END_OF_STREAM:
  case DOTS_EVT_EVENT_ERROR:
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

#endif /* DOTS_COMPOSER_INC */
