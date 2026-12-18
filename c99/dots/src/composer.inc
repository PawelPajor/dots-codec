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

#endif /* DOTS_COMPOSER_INC */
