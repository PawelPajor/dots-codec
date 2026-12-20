// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file frame.hpp
/// A frame, and its requirements.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "header.hpp"

#include <cstdint>
#include <vector>

namespace dots {

/// A run: blocks from a cell on.
struct run {
  coordinate_2d position;           ///< the cell of the first block
  std::vector<std::uint8_t> blocks; ///< one block per octet

  friend auto operator==(const run &, const run &) -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame {
  bool clear;            ///< the frame starts with a clear
  std::vector<run> runs; ///< its runs, in stream order

  friend auto operator==(const frame &, const frame &) -> bool = default;
};

namespace detail {

// The stream requirements of a frame of a stream with the header h.
constexpr auto check(const header &h, const frame &f) -> code {

  const auto [width, height] = h.dimensions;
  for (const run &r : f.runs) {
    const auto [x, y] = r.position;
    if (x >= width || y >= height || r.blocks.size() > width - x) {
      return code::outside_grid;
    }
  }

  return code::ok;
}

} // namespace detail

} // namespace dots
