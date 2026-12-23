// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file cell.hpp
/// A cell of the state, and its Braille pattern.

#pragma once

#include <cstdint>

namespace dtan {

/// A cell of the state.
struct cell_t {
  char32_t character_; ///< 0 if it has none
  std::uint8_t block_;

  friend auto operator==(const cell_t &, const cell_t &) -> bool = default;
};

/// The Braille pattern of a block (Section 5 of dtan/content.md).
///
/// @param block a block
/// @return its Braille pattern, U+2800 to U+28FF
constexpr auto braille(std::uint8_t block) -> char32_t {
  constexpr std::uint8_t added[] = {0x01, 0x08, 0x02, 0x10,
                                    0x04, 0x20, 0x40, 0x80};
  char32_t pattern = 0x2800;

  for (int bit = 0; bit < 8; ++bit) {
    if ((block >> bit) & 1) {
      pattern += added[bit];
    }
  }

  return pattern;
}

} // namespace dtan
