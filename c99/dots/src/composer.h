/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file composer.h
 * The composer.
 */

#ifndef DOTS_COMPOSER_H
#define DOTS_COMPOSER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "events.h"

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

#endif /* DOTS_COMPOSER_H */
