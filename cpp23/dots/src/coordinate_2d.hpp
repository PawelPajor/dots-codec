// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file coordinate_2d.hpp
/// 2D coordinates.

#pragma once

#include <cstdint>

namespace dots {

/// 2D coordinates (Section 4.4).
struct coordinate_2d {
  std::uint64_t x; ///< the column
  std::uint64_t y; ///< the row

  friend auto operator==(const coordinate_2d &, const coordinate_2d &)
      -> bool = default;
};

} // namespace dots
