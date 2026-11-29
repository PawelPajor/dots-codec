// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file decoder.hpp
/// The decoder, and what it reads.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "leb128_reader.hpp"
#include "step.hpp"
#include "tokens.hpp"
#include "utf8_reader.hpp"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace dots {

/// What a call of decoder::feed read.
struct fed {
  std::size_t used;               ///< octets of the input read
  std::optional<frame> completed; ///< the frame that ended at the last of them
};

/// Reads a stream fed in pieces of any size, in order.
class decoder {
public:
  /// Reads input up to the end of the next frame, and gives that frame, or
  /// all input and no frame. The rest of the input, input.subspan(used), is
  /// for the next call. After end-of-stream, uses all input and ignores it
  /// (STR-2); after an error, gives it again.
  ///
  /// @param input the next octets of the stream
  /// @return what was read, or the error of the stream
  auto feed(std::span<const std::byte> input) -> std::expected<fed, error> {
    fed result{0, std::nullopt};

    for (const std::byte octet : input) {
      if (state_ == state::ended || state_ == state::failed) {
        break;
      }
      step(std::to_integer<std::uint8_t>(octet), result.completed);
      ++offset_;
      ++result.used;
      if (result.completed) {
        return result;
      }
    }
    if (failure_) {
      return std::unexpected(*failure_);
    }
    result.used = input.size();
    return result;
  }

  /// Ends the input.
  ///
  /// @return nothing, or TRUNCATED if the stream has not ended, or the
  /// error of the stream
  auto finish() -> std::expected<void, error> {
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

  state state_ = state::fourcc;
  std::uint64_t offset_ = 0; // of the octet being read
  std::optional<error> failure_;
  std::optional<header> header_;
  header fields_{};
  int field_ = 0; // the next field of the header, in stream order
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
    switch (field_++) {
    case 0:
      fields_.dots_version.major = value;
      if (value != spec_major) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;
    case 1:
      fields_.dots_version.minor = value;
      if (value != spec_minor) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;
    case 2:
      fields_.dots_version.update = value;
      return;
    case 3:
      fields_.flags = value;
      if ((value & ~detail::contains_text) != 0) {
        fail(code::invalid_value, leb128_offset_);
      }
      return;
    case 4:
      fields_.dimensions.x = value;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      }
      return;
    case 5:
      fields_.dimensions.y = value;
      if (value == 0) {
        fail(code::invalid_value, leb128_offset_);
      } else if (fields_.dimensions.x > (UINT64_MAX / value)) {
        fail(code::too_large, leb128_offset_);
      }
      return;
    default:
      fields_.frame_rate = value;
      header_ = fields_;
      state_ = state::frame_start;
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
      if (text_ && (header_->flags & detail::contains_text) == 0) {
        fail(code::unexpected_text, offset_);
        return;
      }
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
    default:
      remaining_ = value;
      characters_ = 0;
      state_ = state::run_data;
      if (remaining_ == 0) {
        end_run();
      }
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

} // namespace dots
