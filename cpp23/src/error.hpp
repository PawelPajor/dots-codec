// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file error.hpp
/// Result codes, and failures.

#pragma once

#include <cstdint>
#include <string_view>

namespace dots {

/// Result codes: the non-negative ones with the values of the
/// specification, the negative ones for failures it leaves out (ERR-4).
enum class code : std::int8_t {
  out_of_order = -1, ///< a call the state of the object does not allow
  ok = 0,
  unsupported_version = 1,
  invalid_value = 2,
  unexpected_text = 3,
  outside_grid = 4,
  truncated = 5,
  malformed = 6,
  too_large = 7,
  invalid_text = 8,
};

/// The name of a code, as the specification writes it.
///
/// @param c a code
/// @return its name, or empty if the code is unknown
constexpr auto code_name(code c) noexcept -> std::string_view {
  switch (c) {
  case code::out_of_order:
    return "OUT_OF_ORDER";
  case code::ok:
    return "OK";
  case code::unsupported_version:
    return "UNSUPPORTED_VERSION";
  case code::invalid_value:
    return "INVALID_VALUE";
  case code::unexpected_text:
    return "UNEXPECTED_TEXT";
  case code::outside_grid:
    return "OUTSIDE_GRID";
  case code::truncated:
    return "TRUNCATED";
  case code::malformed:
    return "MALFORMED";
  case code::too_large:
    return "TOO_LARGE";
  case code::invalid_text:
    return "INVALID_TEXT";
  }
  return {};
}

/// A failure: its code, and where.
struct error {
  code reason;
  /// For a decoder, the offset in the stream (Section 8); for an encoder,
  /// the number of octets it has written; for a composer, which has no
  /// stream, always 0.
  std::uint64_t offset;

  friend auto operator==(const error &, const error &) -> bool = default;
};

} // namespace dots
