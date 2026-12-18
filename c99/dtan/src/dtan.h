/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file dtan.h
 * Reader and writer of DTAN streams, in C99.
 *
 * Include this header wherever it is needed. In exactly one source
 * file, define DTAN_IMPLEMENTATION before including it. Both parts
 * compile as C++11 and later too.
 *
 * The interface reads and writes a stream event by event and allocates
 * nothing. Names of the event interface start with `dtan_evt_`, others
 * with `dtan_`. Macros and constants are in capitals: `DTAN_EVT_`,
 * `DTAN_`.
 *
 * Names of the implementation start with `dtan_detail_evt_` or
 * `dtan_detail_`, and in capitals likewise.
 * They are not part of the interface, and may change at any time.
 *
 * The private state of a struct `dtan_evt_x` is its member `prv`, of
 * type `struct dtan_detail_evt_x_prv`.
 */

/**
 * @mainpage DTAN in C99
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DTAN" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DTAN](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dtan.h: no dependencies. See dtan.h for how to include it.
 *
 * It reads and writes a stream @ref events "event by event" and
 * allocates nothing: a @ref reader "reader", a @ref writer "writer",
 * and a @ref composer "composer" that keeps the state of the grid.
 *
 * Examples:
 *
 * - @ref event_read.c reads a stream and prints each frame.
 * - @ref event_write.c writes a stream of three frames.
 */
/**
 * @example event_read.c
 * Reads a stream and prints each frame.
 */
/**
 * @example event_write.c
 * Writes a stream of three frames.
 */

#ifndef DTAN_H
#define DTAN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The major version a stream carries (HDR-1). */
#define DTAN_SPEC_MAJOR 0

/** The minor version a stream carries (HDR-1). */
#define DTAN_SPEC_MINOR 3

#include "code.h"
#include "composer.h"
#include "events.h"
#include "reader.h"
#include "writer.h"

#ifdef __cplusplus
}
#endif

#endif /* DTAN_H */

#if defined(DTAN_IMPLEMENTATION) && !defined(DTAN_IMPLEMENTATION_DONE)
#define DTAN_IMPLEMENTATION_DONE

/** An initializer of a struct with all members zero, in C and C++. */
#ifdef __cplusplus
#define DTAN_DETAIL_ZERO                                                       \
  {                                                                            \
  }
#else
#define DTAN_DETAIL_ZERO {0}
#endif

#include "code.inc"
#include "composer.inc"
#include "reader.inc"
#include "writer.inc"

#endif /* DTAN_IMPLEMENTATION */
