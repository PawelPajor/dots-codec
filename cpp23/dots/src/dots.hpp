// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file dots.hpp
/// Reader and writer of DOTS streams, in C++23.
///
/// A decoder reads a stream from octets fed to it one by one, and gives it
/// event by event: a clear, a run, the end of a frame. A composer applies the
/// events to the state of the grid. An encoder writes frames to an output
/// iterator.
/// Nothing throws: every failure is an error, in a std::expected. Names in
/// dots::detail are not part of the interface, and may change at any time.

// @htmlonly keeps the "///" of each line: this block is /** */.
/**
 * @mainpage DOTS in C++23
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
 * header, dots.hpp: standard library only.
 *
 * A dots::decoder_t reads a stream event by event, one run at a time, a
 * dots::composer_t applies the events to the state of the grid, and a
 * dots::encoder_t writes frames.
 *
 * Examples:
 *
 * - @ref read.cpp reads a stream and prints each frame.
 * - @ref write.cpp writes a stream of three frames.
 */
/**
 * @example read.cpp
 * Reads a stream and prints each frame.
 */
/**
 * @example write.cpp
 * Writes a stream of three frames.
 */

#pragma once

#include "braille.hpp"
#include "composer.hpp"
#include "coordinate_2d.hpp"
#include "decoder.hpp"
#include "encoder.hpp"
#include "error.hpp"
#include "event.hpp"
#include "frame.hpp"
#include "header.hpp"
