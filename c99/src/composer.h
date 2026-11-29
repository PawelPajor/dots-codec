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
 * Applies the events of a reader to the state of the grid (CMP-1 to
 * CMP-3), in cells the caller provides. The composer allocates
 * nothing. The surface of a cell is its character if it has one,
 * otherwise its block, which dots_braille can show.
 *
 * @code
 * struct dots_evt_composer composer;
 *
 * on DOTS_EVT_EVENT_HEADER:
 *   if (!dots_evt_composer_init(&composer, &event.header, cells, count)) {
 *     ... the grid has more cells than count ...
 *   }
 * on any other event:
 *   dots_evt_composer_apply(&composer, &event);
 * on DOTS_EVT_EVENT_END_OF_TEXT:
 *   ... cells hold the state left by the frame ...
 * @endcode
 *
 * @{
 */

/** A cell of the state: cell (x, y) is at index y * columns + x. */
struct dots_cell {
  uint32_t character; /**< its character, or 0 if it has none */
  unsigned char block;
};

/** The state of a composer: private, it may change at any time. */
struct dots_detail_evt_composer_prv {
  struct dots_cell *cells;
  size_t columns;
  size_t rows;
  size_t next; /**< the index of the next cell of the run */
  bool text;   /**< the run is in the text layer */
};

/** A composer. */
struct dots_evt_composer {
  struct dots_detail_evt_composer_prv prv; /**< private */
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
bool dots_evt_composer_init(struct dots_evt_composer *composer,
                            const struct dots_header *header,
                            struct dots_cell *cells, size_t count);

/**
 * Applies an event of the reader that read the header given to
 * dots_evt_composer_init. A frame with a clear and a chunk change the
 * state, a run says where its chunks go, other events do nothing.
 *
 * @param composer the composer
 * @param event the event
 */
void dots_evt_composer_apply(struct dots_evt_composer *composer,
                             const struct dots_evt_event *event);

/**
 * The Braille pattern of a block (Section 5 of dots-content.md).
 *
 * @param block a block
 * @return its code point, from U+2800 to U+28FF
 */
uint32_t dots_braille(unsigned char block);

/** @} */

#endif /* DOTS_COMPOSER_H */
