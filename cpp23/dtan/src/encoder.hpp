// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file encoder.hpp
/// The encoder.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "tokens.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <utility>

namespace dtan {

/// Writes a stream: start, then put for each frame, then finish. A call out
/// of that order is refused with OUT_OF_ORDER, and changes nothing.
class encoder {
public:
  /// Writes the header. A refused header writes nothing.
  ///
  /// @tparam O the type of the output iterator
  /// @param h the header
  /// @param out where to write
  /// @return out past the octets written, or the error
  template <std::output_iterator<std::byte> O>
  auto start(const header &h, O out) -> std::expected<O, error> {

    if (state_ != state::initial) {
      return refuse(code::out_of_order);
    }

    if (const code c = detail::check(h); c != code::ok) {
      return refuse(c);
    }

    header_ = h;
    state_ = state::started;

    for (const std::uint8_t octet : detail::fourcc) {
      out = write(octet, std::move(out));
    }

    out = write_leb128(h.dtan_version.major, std::move(out));
    out = write_leb128(h.dtan_version.minor, std::move(out));
    out = write_leb128(h.dtan_version.update, std::move(out));
    out = write_leb128(h.dimensions.x, std::move(out));
    out = write_leb128(h.dimensions.y, std::move(out));
    return write_leb128(h.frame_rate, std::move(out));
  }

  /// Writes a frame, checking each run when its turn comes. A refused run is
  /// not written, but what comes before it in the frame is: the stream cannot
  /// go on, and every later call is refused with OUT_OF_ORDER.
  ///
  /// @tparam O the type of the output iterator
  /// @param f the frame
  /// @param out where to write
  /// @return out past the octets written, or the error
  template <std::output_iterator<std::byte> O>
  auto put(const frame &f, O out) -> std::expected<O, error> {

    if (state_ != state::started) {
      return refuse(code::out_of_order);
    }

    if (f.clear) {
      out = write(detail::token_clear, std::move(out));
    }

    for (const block_run &run : f.block_layer) {
      if (const code c = detail::check(header_, run); c != code::ok) {
        state_ = state::failed;
        return refuse(c);
      }

      out = write_run(run.position, run.blocks, std::move(out));
    }

    out = write(detail::token_end_of_blocks, std::move(out));

    for (const text_run &run : f.text_layer) {
      if (const code c = detail::check(header_, run); c != code::ok) {
        state_ = state::failed;
        return refuse(c);
      }

      out = write_run(run.position, run.text, std::move(out));
    }

    return write(detail::token_end_of_text, std::move(out));
  }

  /// Writes end-of-stream.
  ///
  /// @tparam O the type of the output iterator
  /// @param out where to write
  /// @return out past the octet written, or the error
  template <std::output_iterator<std::byte> O>
  auto finish(O out) -> std::expected<O, error> {
    if (state_ != state::started) {
      return refuse(code::out_of_order);
    }
    state_ = state::finished;
    return write(detail::token_end_of_stream, std::move(out));
  }

private:
  enum class state : std::uint8_t { initial, started, finished, failed };

  state state_ = state::initial;
  header header_{};
  std::uint64_t written_ = 0;

  auto refuse(code c) const -> std::unexpected<error> {
    return std::unexpected(error{c, written_});
  }

  template <class O> auto write(std::uint8_t octet, O out) -> O {
    *out = std::byte{octet};
    ++out;
    ++written_;
    return out;
  }

  template <class O> auto write_leb128(std::uint64_t value, O out) -> O {

    while (value >= 0x80) {
      out = write(static_cast<std::uint8_t>(value | 0x80), std::move(out));
      value >>= 7;
    }

    return write(static_cast<std::uint8_t>(value), std::move(out));
  }

  template <class R, class O>
  auto write_run(coordinate_2d position, const R &data, O out) -> O {

    out = write(detail::token_start_of_run, std::move(out));
    out = write_leb128(position.x, std::move(out));
    out = write_leb128(position.y, std::move(out));
    out = write_leb128(data.size(), std::move(out));

    for (const auto octet : data) {
      out = write(static_cast<std::uint8_t>(octet), std::move(out));
    }

    return out;
  }
};

} // namespace dtan
