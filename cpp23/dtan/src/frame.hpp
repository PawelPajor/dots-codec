// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file frame.hpp
/// A frame, and its requirements.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "header.hpp"
#include "utf8_reader.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace dtan {

/// A run of the block layer.
struct block_run_t {
  coordinate_2d_t position_;         ///< the cell of the first block
  std::vector<std::uint8_t> blocks_; ///< one block per octet

  friend auto operator==(const block_run_t &, const block_run_t &)
      -> bool = default;
};

/// A run of the text layer.
struct text_run_t {
  coordinate_2d_t position_; ///< the cell of the first character
  std::string text_;         ///< UTF-8

  friend auto operator==(const text_run_t &, const text_run_t &)
      -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame_t {
  bool clear_;                           ///< the frame starts with a clear
  std::vector<block_run_t> block_layer_; ///< the runs of the block layer
  std::vector<text_run_t> text_layer_;   ///< the runs of the text layer

  friend auto operator==(const frame_t &, const frame_t &) -> bool = default;
};

namespace detail {

// Whether a position is in the grid of a stream with the header h.
constexpr auto inside(const header_t &h, coordinate_2d_t p) -> bool {
  return p.x_ < h.dimensions_.x_ && p.y_ < h.dimensions_.y_;
}

// The stream requirements of a block run of a stream with the header h.
constexpr auto check(const header_t &h, const block_run_t &run) -> code {
  if (!inside(h, run.position_) ||
      run.blocks_.size() > h.dimensions_.x_ - run.position_.x_) {
    return code::outside_grid;
  }

  return code::ok;
}

// The stream requirements of a text run of a stream with the header h.
constexpr auto check(const header_t &h, const text_run_t &run) -> code {
  std::uint64_t characters = 0;

  if (!inside(h, run.position_)) {
    return code::outside_grid;
  }

  if (!each_character(run.text_, [&](char32_t) -> void { ++characters; })) {
    return code::invalid_text;
  }

  if (characters > h.dimensions_.x_ - run.position_.x_) {
    return code::outside_grid;
  }

  return code::ok;
}

} // namespace detail

} // namespace dtan
