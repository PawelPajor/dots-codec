// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file leb128_reader.hpp
/// A leb128 reader, octet by octet.

#pragma once

#include "step.hpp"

#include <cstdint>

namespace dtan::detail {

// A leb128 (Section 4.1), octet by octet. A value above MAX_VALUE is known
// only once the leb128 ends: an octet sequence that never matches has no
// value (INT-2).
struct leb128_reader_t {

  std::uint64_t value_ = 0;
  unsigned shift_ = 0;
  bool too_large_ = false;

  constexpr auto put(std::uint8_t octet) -> step {
    const std::uint64_t payload = octet & 0x7F;

    if (shift_ < 63) {
      value_ |= payload << shift_;
    } else if (shift_ == 63) {
      too_large_ = too_large_ || payload > 1;
      value_ |= payload << shift_;
    } else {
      too_large_ = too_large_ || payload != 0;
    }

    if (octet & 0x80) {
      shift_ = shift_ < 70 ? shift_ + 7 : shift_;
      return step::more;
    }
    return shift_ != 0 && octet == 0 ? step::invalid : step::done;
  }
};

} // namespace dtan::detail
