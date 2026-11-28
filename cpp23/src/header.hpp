// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file header.hpp
/// The header of a stream, and its requirements.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"

#include <cstdint>

namespace dots {

/// The major version a stream carries (HDR-1).
inline constexpr std::uint64_t spec_major = 0;

/// The minor version a stream carries (HDR-1).
inline constexpr std::uint64_t spec_minor = 1;

/// A version (Section 4.3).
struct version {
  std::uint64_t major;
  std::uint64_t minor;
  std::uint64_t update;

  friend auto operator==(const version &, const version &) -> bool = default;
};

/// The header of a stream (Section 5).
struct header {
  version dots_version;
  std::uint64_t flags;      ///< bit 0: contains-text
  coordinate_2d dimensions; ///< columns, rows
  std::uint64_t frame_rate;

  friend auto operator==(const header &, const header &) -> bool = default;
};

namespace detail {

inline constexpr std::uint64_t contains_text = 1;

// The stream requirements of a header.
constexpr auto check(const header &h) -> code {
  if (h.dots_version.major != spec_major ||
      h.dots_version.minor != spec_minor) {
    return code::unsupported_version;
  }
  if (h.dimensions.x == 0 || h.dimensions.y == 0 ||
      (h.flags & ~contains_text) != 0) {
    return code::invalid_value;
  }
  if (h.dimensions.x > (UINT64_MAX / h.dimensions.y)) {
    return code::too_large;
  }
  return code::ok;
}

} // namespace detail

} // namespace dots
