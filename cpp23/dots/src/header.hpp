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
inline constexpr std::uint64_t spec_minor = 3;

/// A version (Section 4.3).
struct version_t {
  std::uint64_t major_;
  std::uint64_t minor_;
  std::uint64_t update_;

  friend auto operator==(const version_t &, const version_t &)
      -> bool = default;
};

/// The header of a stream (Section 5).
struct header_t {
  version_t dots_version_;
  coordinate_2d_t dimensions_; ///< columns, rows
  std::uint64_t frame_rate_;

  friend auto operator==(const header_t &, const header_t &) -> bool = default;
};

namespace detail {

// The stream requirements of a header.
constexpr auto check(const header_t &h) -> code {

  if (h.dots_version_.major_ != spec_major ||
      h.dots_version_.minor_ != spec_minor) {
    return code::unsupported_version;
  }

  if (h.dimensions_.x_ == 0 || h.dimensions_.y_ == 0) {
    return code::invalid_value;
  }

  if (h.dimensions_.x_ > (UINT64_MAX / h.dimensions_.y_)) {
    return code::too_large;
  }

  return code::ok;
}

} // namespace detail

} // namespace dots
