// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file decoder.hpp
/// The decoder.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "leb128_reader.hpp"
#include "step.hpp"
#include "tokens.hpp"
#include "utf8_reader.hpp"

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace dtan {

/// Reads a stream fed octet by octet, in order.
class decoder {
public:
  /// Reads the next octet of the stream. After end-of-stream, ignores it
  /// (STR-2); after an error, gives the error again.
  ///
  /// @param octet the next octet of the stream
  /// @return the frame that ends at this octet, or nothing if none does, or
  /// the error of the stream
  auto feed(std::byte octet) -> std::expected<std::optional<frame>, error> {
    std::optional<frame> completed;

    step(std::to_integer<std::uint8_t>(octet), completed);
    ++offset_;

    if (failure_) {
      return std::unexpected(*failure_);
    }

    return completed;
  }

  /// Ends the input.
  ///
  /// @return nothing, or INVALID_TEXT if a text run cut short ends inside
  /// a sequence (ERR-5), else TRUNCATED if the stream has not ended, or the
  /// error of the stream
  auto finish() -> std::expected<void, error> {

    if (state_ == state::run_data && text_ && utf8_.pending()) {
      fail(code::invalid_text, sequence_offset_);
    } else if (state_ != state::ended && state_ != state::failed) {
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
  auto stream_header() const noexcept -> const std::optional<header> & {
    return header_;
  }

private:
  enum class state : std::uint8_t {
    fourcc,
    header_field,
    frame_start,
    block_layer,
    text_layer,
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
  std::optional<error> failure_;
  std::optional<header> header_;
  header fields_{};
  header_field_offset field_offset_{header_field_offset::major};
  detail::leb128_reader leb128_;
  std::uint64_t leb128_offset_ = 0;
  frame frame_{};
  bool text_ = false; // the run is in the text layer
  coordinate_2d position_{};
  std::uint64_t remaining_ = 0; // octets of the run still to come
  std::vector<std::uint8_t> blocks_;
  std::string text_data_;
  detail::utf8_reader utf8_;
  std::uint64_t sequence_offset_ = 0; // of the UTF-8 sequence being read
  std::uint64_t characters_ = 0;      // of the text run so far

  auto fail(code c, std::uint64_t offset) -> void {
    failure_ = error{c, offset};
    state_ = state::failed;
  }

  // A leb128 octet: its value once it ends, or nothing.
  auto leb128(std::uint8_t octet) -> std::optional<std::uint64_t> {
    if (leb128_.shift == 0) {
      leb128_offset_ = offset_;
    }

    const detail::step s = leb128_.put(octet);

    if (s == detail::step::more) {
      return std::nullopt;
    }

    const detail::leb128_reader done = std::exchange(leb128_, {});

    if (s == detail::step::invalid) {
      fail(code::malformed, offset_);
      return std::nullopt;
    }
    if (done.too_large) {
      fail(code::too_large, leb128_offset_);
      return std::nullopt;
    }
    return done.value;
  }

  auto step(std::uint8_t octet, std::optional<frame> &completed) -> void {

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
      frame_start(octet, completed);
      return;

    case state::block_layer:
      layer(octet, detail::token_end_of_blocks, completed);
      return;

    case state::text_layer:
      layer(octet, detail::token_end_of_text, completed);
      return;

    case state::run_x:
    case state::run_y:
    case state::run_count:
      if (const auto value = leb128(octet)) {
        run_field(*value);
      }
      return;

    case state::run_data:
      run_data(octet);
      return;

    case state::ended:
    case state::failed:
      return;
    }
  }

  auto header_field(std::uint64_t value) -> void {

    switch (field_offset_) {

    case header_field_offset::major:
      fields_.dtan_version.major = value;
      field_offset_ = header_field_offset::minor;
      if (value != spec_major) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::minor:
      fields_.dtan_version.minor = value;
      field_offset_ = header_field_offset::update;
      if (value != spec_minor) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::update:
      fields_.dtan_version.update = value;
      field_offset_ = header_field_offset::width;
      return;

    case header_field_offset::width:
      fields_.dimensions.x = value;
      field_offset_ = header_field_offset::height;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      }
      return;

    case header_field_offset::height:
      fields_.dimensions.y = value;
      field_offset_ = header_field_offset::frame_rate;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      } else if (fields_.dimensions.x > (UINT64_MAX / value)) {
        fail(code::too_large, leb128_offset_);
      }
      return;

    case header_field_offset::frame_rate:
      fields_.frame_rate = value;
      field_offset_ = header_field_offset::invalid;
      header_ = fields_;
      state_ = state::frame_start;
      return;

    default:
      assert(false && "Invalid header offset");
      return;
    }
  }

  auto frame_start(std::uint8_t octet, std::optional<frame> &completed)
      -> void {

    switch (octet) {

    case detail::token_end_of_stream:
      state_ = state::ended;
      return;

    case detail::token_clear:
      frame_ = frame{true, {}, {}};
      state_ = state::block_layer;
      return;

    case detail::token_start_of_run:
    case detail::token_end_of_blocks:
      frame_ = frame{false, {}, {}};
      state_ = state::block_layer;
      layer(octet, detail::token_end_of_blocks, completed);
      return;

    default:
      fail(code::malformed, offset_);
      return;
    }
  }

  // An octet where a run or the end of the layer comes.
  auto layer(std::uint8_t octet, std::uint8_t end,
             std::optional<frame> &completed) -> void {

    if (octet == detail::token_start_of_run) {
      text_ = state_ == state::text_layer;
      state_ = state::run_x;
    } else if (octet != end) {
      fail(code::malformed, offset_);
    } else if (state_ == state::block_layer) {
      state_ = state::text_layer;
    } else {
      completed = std::move(frame_);
      frame_ = {};
      state_ = state::frame_start;
    }
  }

  auto run_field(std::uint64_t value) -> void {

    switch (state_) {

    case state::run_x:
      position_.x = value;
      if (value >= header_->dimensions.x) {
        fail(code::outside_grid, leb128_offset_);
        return;
      }
      state_ = state::run_y;
      return;

    case state::run_y:
      position_.y = value;
      if (value >= header_->dimensions.y) {
        fail(code::outside_grid, leb128_offset_);
        return;
      }
      state_ = state::run_count;
      return;

    case state::run_count:
      remaining_ = value;
      characters_ = 0;
      state_ = state::run_data;
      if (remaining_ == 0) {
        end_run();
      }
      return;

    default:
      assert(false && "Invalid run_field value");
      return;
    }
  }

  auto run_data(std::uint8_t octet) -> void {
    const std::uint64_t room = header_->dimensions.x - position_.x;

    if (!text_) {
      if (blocks_.size() >= room) {
        fail(code::outside_grid, offset_);
        return;
      }

      blocks_.push_back(octet);
    } else {
      if (!utf8_.pending()) {
        sequence_offset_ = offset_;
      }

      const detail::step s = utf8_.put(octet);

      if (s == detail::step::invalid ||
          (remaining_ == 1 && s == detail::step::more)) {
        fail(code::invalid_text, sequence_offset_);
        return;
      }

      if (s == detail::step::done && characters_++ >= room) {
        fail(code::outside_grid, sequence_offset_);
        return;
      }

      text_data_.push_back(static_cast<char>(octet));
    }

    if (--remaining_ == 0) {
      end_run();
    }
  }

  auto end_run() -> void {
    if (text_) {
      frame_.text_layer.push_back(text_run{position_, std::move(text_data_)});
      text_data_.clear();
      state_ = state::text_layer;
    } else {
      frame_.block_layer.push_back(block_run{position_, std::move(blocks_)});
      blocks_.clear();
      state_ = state::block_layer;
    }
  }
};

} // namespace dtan
