// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file leb128_reader.hpp
/// A leb128 reader, octet by octet.

#pragma once

#include "step.hpp"

#include <cstdint>

namespace dots::detail {

// A leb128 (Section 4.1), octet by octet. Overflow is known only once the
// leb128 ends: an octet sequence that never matches has no value (INT-2).
struct leb128_reader {
  std::uint64_t value = 0;
  unsigned shift = 0;
  bool overflow = false;

  constexpr auto put(std::uint8_t octet) -> step {
    const std::uint64_t payload = octet & 0x7F;

    if (shift < 63) {
      value |= payload << shift;
    } else if (shift == 63) {
      overflow = overflow || payload > 1;
      value |= payload << shift;
    } else {
      overflow = overflow || payload != 0;
    }
    if (octet & 0x80) {
      shift = shift < 70 ? shift + 7 : shift;
      return step::more;
    }
    return shift != 0 && octet == 0 ? step::invalid : step::done;
  }
};

} // namespace dots::detail
