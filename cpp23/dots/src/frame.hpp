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
struct run_t {
  coordinate_2d_t position_;         ///< the cell of the first block
  std::vector<std::uint8_t> blocks_; ///< one block per octet

  friend auto operator==(const run_t &, const run_t &) -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame_t {
  bool clear_;              ///< the frame starts with a clear
  std::vector<run_t> runs_; ///< its runs, in stream order

  friend auto operator==(const frame_t &, const frame_t &) -> bool = default;
};

namespace detail {

// The stream requirements of a run of a stream with the header h.
constexpr auto check(const header_t &h, const run_t &r) -> code {
  const auto [width, height] = h.dimensions_;
  const auto [x, y] = r.position_;

  if (x >= width || y >= height || r.blocks_.size() > width - x) {
    return code::outside_grid;
  }

  return code::ok;
}

} // namespace detail

} // namespace dots
