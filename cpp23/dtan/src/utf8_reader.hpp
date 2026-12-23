// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file utf8_reader.hpp
/// A UTF-8 reader, octet by octet.

#pragma once

#include "step.hpp"

#include <cstdint>
#include <string_view>

namespace dtan::detail {

// Well-formed UTF-8 (RFC 3629), octet by octet.
struct utf8_reader_t {
  char32_t value_ = 0;
  int needed_ = 0; // continuation octets still to come
  std::uint8_t lower_ = 0x80;
  std::uint8_t upper_ = 0xBF;

  constexpr auto pending() const -> bool { return needed_ != 0; }

  constexpr auto put(std::uint8_t octet) -> step {
    if (needed_ == 0) {
      return lead(octet);
    }

    if (octet < lower_ || octet > upper_) {
      return step::invalid;
    }

    value_ = (value_ << 6) | (octet & 0x3F);
    lower_ = 0x80;
    upper_ = 0xBF;
    --needed_;
    return needed_ == 0 ? step::done : step::more;
  }

private:
  constexpr auto begin(std::uint8_t bits, int continuations) -> step {
    value_ = bits;
    needed_ = continuations;
    return step::more;
  }

  constexpr auto lead(std::uint8_t octet) -> step {
    lower_ = 0x80;
    upper_ = 0xBF;

    if (octet < 0x80) {
      value_ = octet;
      return step::done;
    }

    if (octet >= 0xC2 && octet <= 0xDF) {
      return begin(octet & 0x1F, 1);
    }

    if (octet >= 0xE0 && octet <= 0xEF) {
      lower_ = octet == 0xE0 ? 0xA0 : 0x80;
      upper_ = octet == 0xED ? 0x9F : 0xBF;
      return begin(octet & 0x0F, 2);
    }

    if (octet >= 0xF0 && octet <= 0xF4) {
      lower_ = octet == 0xF0 ? 0x90 : 0x80;
      upper_ = octet == 0xF4 ? 0x8F : 0xBF;
      return begin(octet & 0x07, 3);
    }

    return step::invalid;
  }
};

// The characters of well-formed UTF-8, each given to f in order, or false.
template <class F> constexpr auto each_character(std::string_view text, F f) {
  utf8_reader_t reader;

  for (const char c : text) {
    const step s = reader.put(static_cast<std::uint8_t>(c));

    if (s == step::invalid) {
      return false;
    }

    if (s == step::done) {
      f(reader.value_);
    }
  }

  return !reader.pending();
}

} // namespace dtan::detail
