/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file dots.h
 * Reader and writer of DOTS streams, in C99.
 *
 * Include this header wherever it is needed. In exactly one source
 * file, define DOTS_IMPLEMENTATION before including it. Both parts
 * compile as C++11 and later too.
 *
 * The interface has two levels. The event level, `dots_evt_`, gives
 * and takes a stream event by event and allocates nothing. The model
 * level, `dots_mdl_`, is built on it: it gives and takes whole frames,
 * in memory from the caller. Names both levels share start with
 * `dots_`. Macros and constants are in capitals: `DOTS_EVT_`,
 * `DOTS_MDL_`, `DOTS_`.
 *
 * Names of the implementation start with `dots_detail_evt_`,
 * `dots_detail_mdl_`, or `dots_detail_` if both levels share them, and
 * in capitals likewise.
 * They are not part of the interface, and may change at any time.
 *
 * The private state of a struct `dots_evt_x` is its member `prv`, of
 * type `struct dots_detail_evt_x_prv`, and likewise for `dots_mdl_x`.
 */

/**
 * @mainpage DOTS in C99
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DOTS" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DOTS](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dots.h: no dependencies. See dots.h for how to include it.
 *
 * The @ref model "model level" reads and writes whole frames, with
 * memory from the caller. The event level reads and writes a stream
 * @ref events "event by event" and allocates nothing: a
 * @ref reader "reader", a @ref writer "writer", and a
 * @ref composer "composer" that keeps the state of the grid.
 *
 * Examples:
 *
 * - @ref model_read.c reads a stream and prints each frame.
 * - @ref model_write.c writes a stream of three frames.
 * - @ref event_read.c is model_read.c at the event level.
 * - @ref event_write.c is model_write.c at the event level: the same octets.
 */
/**
 * @example model_read.c
 * Reads a stream at the model level and prints each frame.
 */
/**
 * @example model_write.c
 * Writes a stream of three frames at the model level.
 */
/**
 * @example event_read.c
 * Reads a stream at the event level and prints each frame.
 */
/**
 * @example event_write.c
 * Writes a stream of three frames at the event level.
 */

#ifndef DOTS_H
#define DOTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The major version a stream carries (HDR-1). */
#define DOTS_SPEC_MAJOR 0

/** The minor version a stream carries (HDR-1). */
#define DOTS_SPEC_MINOR 2

#include "code.h"
#include "composer.h"
#include "events.h"
#include "model.h"
#include "reader.h"
#include "writer.h"

#ifdef __cplusplus
}
#endif

#endif /* DOTS_H */

#if defined(DOTS_IMPLEMENTATION) && !defined(DOTS_IMPLEMENTATION_DONE)
#define DOTS_IMPLEMENTATION_DONE

/** An initializer of a struct with all members zero, in C and C++. */
#ifdef __cplusplus
#define DOTS_DETAIL_ZERO                                                       \
  {                                                                            \
  }
#else
#define DOTS_DETAIL_ZERO {0}
#endif

#include "code.inc"
#include "composer.inc"
#include "model.inc"
#include "reader.inc"
#include "writer.inc"

#endif /* DOTS_IMPLEMENTATION */
