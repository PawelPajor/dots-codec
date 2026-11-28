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

namespace dots {

/// A run of the block layer.
struct block_run {
  coordinate_2d position;           ///< the cell of the first block
  std::vector<std::uint8_t> blocks; ///< one block per octet

  friend auto operator==(const block_run &, const block_run &)
      -> bool = default;
};

/// A run of the text layer.
struct text_run {
  coordinate_2d position; ///< the cell of the first character
  std::string text;       ///< UTF-8

  friend auto operator==(const text_run &, const text_run &) -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame {
  bool clear;                         ///< the frame starts with a clear
  std::vector<block_run> block_layer; ///< the runs of the block layer
  std::vector<text_run> text_layer;   ///< the runs of the text layer

  friend auto operator==(const frame &, const frame &) -> bool = default;
};

namespace detail {

// The stream requirements of a frame of a stream with the header h.
constexpr auto check(const header &h, const frame &f) -> code {
  const auto inside = [&](coordinate_2d p) -> bool {
    return p.x < h.dimensions.x && p.y < h.dimensions.y;
  };

  for (const block_run &run : f.block_layer) {
    if (!inside(run.position) ||
        run.blocks.size() > h.dimensions.x - run.position.x) {
      return code::outside_grid;
    }
  }
  if (!f.text_layer.empty() && (h.flags & contains_text) == 0) {
    return code::unexpected_text;
  }
  for (const text_run &run : f.text_layer) {
    std::uint64_t characters = 0;

    if (!inside(run.position)) {
      return code::outside_grid;
    }
    if (!each_character(run.text, [&](char32_t) -> void { ++characters; })) {
      return code::invalid_text;
    }
    if (characters > h.dimensions.x - run.position.x) {
      return code::outside_grid;
    }
  }
  return code::ok;
}

} // namespace detail

} // namespace dots
