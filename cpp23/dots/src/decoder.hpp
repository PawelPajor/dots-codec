// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file decoder.hpp
/// The decoder.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "event.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "leb128_reader.hpp"
#include "step.hpp"
#include "tokens.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <utility>
#include <vector>

namespace dots {

/// Reads a stream fed octet by octet, in order. Holds one run at most, never
/// a frame.
class decoder_t {
public:
  /// Reads the next octet of the stream. After end-of-stream, ignores it
  /// (STR-2); after an error, gives the error again.
  ///
  /// @param octet the next octet of the stream
  /// @return the event that ends at this octet, or nothing if none does, or
  /// the error of the stream
  auto feed(std::byte octet) -> std::expected<std::optional<event_t>, error_t> {
    std::optional<event_t> ended;

    step(std::to_integer<std::uint8_t>(octet), ended);
    ++offset_;

    if (failure_) {
      return std::unexpected(*failure_);
    }

    return ended;
  }

  /// Ends the input.
  ///
  /// @return nothing, or TRUNCATED if the stream has not ended, or the
  /// error of the stream
  auto finish() -> std::expected<void, error_t> {

    if (state_ != state::ended && state_ != state::failed) {
      fail(code::truncated, offset_);
    }

    if (failure_) {
      return std::unexpected(*failure_);
    }

    return {};
  }

  /// The header of the stream.
  ///
  /// @return the header, once read
  auto stream_header() const noexcept -> const std::optional<header_t> & {
    return header_;
  }

private:
  enum class state : std::uint8_t {
    fourcc,
    header_field,
    frame_start,
    runs,
    run_x,
    run_y,
    run_count,
    run_data,
    ended,
    failed,
  };

  enum class header_field_offset {
    major,
    minor,
    update,
    width,
    height,
    frame_rate,
    invalid
  };

  state state_ = state::fourcc;
  std::uint64_t offset_ = 0; // of the octet being read
  std::optional<error_t> failure_;
  std::optional<header_t> header_;
  header_t fields_{};
  header_field_offset field_offset_{header_field_offset::major};
  detail::leb128_reader_t leb128_;
  std::uint64_t leb128_offset_ = 0;
  coordinate_2d_t position_{};
  std::uint64_t remaining_ = 0; // octets of the run still to come
  std::vector<std::uint8_t> blocks_;

  auto fail(code c, std::uint64_t offset) -> void {
    failure_ = error_t{c, offset};
    state_ = state::failed;
  }

  // A leb128 octet: its value once it ends, or nothing.
  auto leb128(std::uint8_t octet) -> std::optional<std::uint64_t> {
    if (leb128_.shift_ == 0) {
      leb128_offset_ = offset_;
    }

    const detail::step s = leb128_.put(octet);

    if (s == detail::step::more) {
      return std::nullopt;
    }

    const detail::leb128_reader_t done = std::exchange(leb128_, {});

    if (s == detail::step::invalid) {
      fail(code::malformed, offset_);
      return std::nullopt;
    }

    if (done.too_large_) {
      fail(code::too_large, leb128_offset_);
      return std::nullopt;
    }

    return done.value_;
  }

  auto step(std::uint8_t octet, std::optional<event_t> &ended) -> void {

    switch (state_) {

    case state::fourcc:
      if (octet != detail::fourcc[offset_]) {
        fail(code::malformed, offset_);
      } else if (offset_ == 3) {
        state_ = state::header_field;
      }
      return;

    case state::header_field:
      if (const auto value = leb128(octet)) {
        header_field(*value);
      }
      return;

    case state::frame_start:
      frame_start(octet, ended);
      return;

    case state::runs:
      runs(octet, ended);
      return;

    case state::run_x:
    case state::run_y:
    case state::run_count:
      if (const auto value = leb128(octet)) {
        run_field(*value, ended);
      }
      return;

    case state::run_data:
      run_data(octet, ended);
      return;

    case state::ended:
    case state::failed:
      return;
    }
  }

  auto header_field(std::uint64_t value) -> void {

    switch (field_offset_) {

    case header_field_offset::major:
      fields_.dots_version_.major_ = value;
      field_offset_ = header_field_offset::minor;
      if (value != spec_major) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::minor:
      fields_.dots_version_.minor_ = value;
      field_offset_ = header_field_offset::update;
      if (value != spec_minor) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::update:
      fields_.dots_version_.update_ = value;
      field_offset_ = header_field_offset::width;
      return;

    case header_field_offset::width:
      fields_.dimensions_.x_ = value;
      field_offset_ = header_field_offset::height;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      }
      return;

    case header_field_offset::height:
      fields_.dimensions_.y_ = value;
      field_offset_ = header_field_offset::frame_rate;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      } else if (fields_.dimensions_.x_ > (UINT64_MAX / value)) {
        fail(code::too_large, leb128_offset_);
      }
      return;

    case header_field_offset::frame_rate:
      fields_.frame_rate_ = value;
      field_offset_ = header_field_offset::invalid;
      header_ = fields_;
      state_ = state::frame_start;
      return;

    default:
      assert(false && "Invalid header offset");
      return;
    }
  }

  auto frame_start(std::uint8_t octet, std::optional<event_t> &ended) -> void {

    switch (octet) {

    case detail::token_end_of_stream:
      state_ = state::ended;
      return;

    case detail::token_clear:
      ended = clear_t{};
      state_ = state::runs;
      return;

    case detail::token_start_of_run:
    case detail::token_end_of_blocks:
      state_ = state::runs;
      runs(octet, ended);
      return;

    default:
      fail(code::malformed, offset_);
      return;
    }
  }

  // An octet where a run or end-of-blocks comes.
  auto runs(std::uint8_t octet, std::optional<event_t> &ended) -> void {
    if (octet == detail::token_start_of_run) {
      state_ = state::run_x;
    } else if (octet != detail::token_end_of_blocks) {
      fail(code::malformed, offset_);
    } else {
      ended = end_of_frame_t{};
      state_ = state::frame_start;
    }
  }

  auto run_field(std::uint64_t value, std::optional<event_t> &ended) -> void {

    switch (state_) {

    case state::run_x:
      position_.x_ = value;
      if (value >= header_->dimensions_.x_) {
        fail(code::outside_grid, leb128_offset_);
        return;
      }
      state_ = state::run_y;
      return;

    case state::run_y:
      position_.y_ = value;
      if (value >= header_->dimensions_.y_) {
        fail(code::outside_grid, leb128_offset_);
        return;
      }
      state_ = state::run_count;
      return;

    case state::run_count:
      remaining_ = value;
      state_ = state::run_data;
      if (remaining_ == 0) {
        end_run(ended);
      }
      return;

    default:
      assert(false && "Invalid run_field value");
      return;
    }
  }

  auto run_data(std::uint8_t octet, std::optional<event_t> &ended) -> void {
    if (blocks_.size() >= header_->dimensions_.x_ - position_.x_) {
      fail(code::outside_grid, offset_);
      return;
    }

    blocks_.push_back(octet);
    if (--remaining_ == 0) {
      end_run(ended);
    }
  }

  auto end_run(std::optional<event_t> &ended) -> void {
    ended = run_t{position_, std::exchange(blocks_, {})};
    state_ = state::runs;
  }
};

} // namespace dots
