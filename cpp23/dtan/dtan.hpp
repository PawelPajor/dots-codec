// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file dtan.hpp
/// Reader and writer of DTAN streams, in C++23.
///
/// A decoder reads a stream from octets fed to it one by one, and gives it
/// event by event: a clear, a run, the end of a frame. A composer applies the
/// events to the state of the grid. An encoder writes frames to an output
/// iterator.
/// Nothing throws: every failure is an error, in a std::expected. Names in
/// dtan::detail are not part of the interface, and may change at any time.

// @htmlonly keeps the "///" of each line: this block is /** */.
/**
 * @mainpage DTAN in C++23
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DTAN" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DTAN](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dtan.hpp: standard library only.
 *
 * A dtan::decoder_t reads a stream event by event, one run at a time, a
 * dtan::composer_t applies the events to the state of the grid, and a
 * dtan::encoder_t writes frames.
 *
 * Examples:
 *
 * - @ref read.cpp reads a stream and prints each frame.
 * - @ref write.cpp writes a stream of three frames.
 */
/**
 * @example read.cpp
 * Reads a stream and prints each frame.
 */
/**
 * @example write.cpp
 * Writes a stream of three frames.
 */

#ifndef DTAN_HPP
#define DTAN_HPP

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dtan {

/// A cell of the state.
struct cell_t {
  char32_t character_; ///< 0 if it has none
  std::uint8_t block_;

  friend auto operator==(const cell_t &, const cell_t &) -> bool = default;
};

/// The Braille pattern of a block (Section 5 of dtan/content.md).
///
/// @param block a block
/// @return its Braille pattern, U+2800 to U+28FF
constexpr auto braille(std::uint8_t block) -> char32_t {
  constexpr std::uint8_t added[] = {0x01, 0x08, 0x02, 0x10,
                                    0x04, 0x20, 0x40, 0x80};
  char32_t pattern = 0x2800;

  for (int bit = 0; bit < 8; ++bit) {
    if ((block >> bit) & 1) {
      pattern += added[bit];
    }
  }

  return pattern;
}

} // namespace dtan

namespace dtan {

/// 2D coordinates (Section 4.4).
struct coordinate_2d_t {
  std::uint64_t x_; ///< the column
  std::uint64_t y_; ///< the row

  friend auto operator==(const coordinate_2d_t &, const coordinate_2d_t &)
      -> bool = default;
};

} // namespace dtan

namespace dtan {

/// Result codes: the non-negative ones with the values of the
/// specification, the negative ones for failures it leaves out (ERR-4).
enum class code : std::int8_t {
  out_of_order = -1, ///< a call the state of the object does not allow
  ok = 0,
  unsupported_version = 1,
  invalid_value = 2,
  outside_grid = 3,
  truncated = 4,
  malformed = 5,
  too_large = 6,
  invalid_text = 7,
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
struct error_t {
  code reason_;
  /// For a decoder, the offset in the stream (Section 8); for an encoder,
  /// the number of octets it has written; for a composer, which has no
  /// stream, always 0.
  std::uint64_t offset_;

  friend auto operator==(const error_t &, const error_t &) -> bool = default;
};

} // namespace dtan

namespace dtan {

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
  version_t dtan_version_;
  coordinate_2d_t dimensions_; ///< columns, rows
  std::uint64_t frame_rate_;

  friend auto operator==(const header_t &, const header_t &) -> bool = default;
};

namespace detail {

// The stream requirements of a header.
constexpr auto check(const header_t &h) -> code {
  if (h.dtan_version_.major_ != spec_major ||
      h.dtan_version_.minor_ != spec_minor) {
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

} // namespace dtan

namespace dtan::detail {

// The result of giving an octet to an incremental parser.
enum class step : std::uint8_t { more, done, invalid };

} // namespace dtan::detail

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

namespace dtan {

/// A run of the block layer.
struct block_run_t {
  coordinate_2d_t position_;         ///< the cell of the first block
  std::vector<std::uint8_t> blocks_; ///< one block per octet

  friend auto operator==(const block_run_t &, const block_run_t &)
      -> bool = default;
};

/// A run of the text layer.
struct text_run_t {
  coordinate_2d_t position_; ///< the cell of the first character
  std::string text_;         ///< UTF-8

  friend auto operator==(const text_run_t &, const text_run_t &)
      -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame_t {
  bool clear_;                           ///< the frame starts with a clear
  std::vector<block_run_t> block_layer_; ///< the runs of the block layer
  std::vector<text_run_t> text_layer_;   ///< the runs of the text layer

  friend auto operator==(const frame_t &, const frame_t &) -> bool = default;
};

namespace detail {

// Whether a position is in the grid of a stream with the header h.
constexpr auto inside(const header_t &h, coordinate_2d_t p) -> bool {
  return p.x_ < h.dimensions_.x_ && p.y_ < h.dimensions_.y_;
}

// The stream requirements of a block run of a stream with the header h.
constexpr auto check(const header_t &h, const block_run_t &run) -> code {
  if (!inside(h, run.position_) ||
      run.blocks_.size() > h.dimensions_.x_ - run.position_.x_) {
    return code::outside_grid;
  }

  return code::ok;
}

// The stream requirements of a text run of a stream with the header h.
constexpr auto check(const header_t &h, const text_run_t &run) -> code {
  std::uint64_t characters = 0;

  if (!inside(h, run.position_)) {
    return code::outside_grid;
  }

  if (!each_character(run.text_, [&](char32_t) -> void { ++characters; })) {
    return code::invalid_text;
  }

  if (characters > h.dimensions_.x_ - run.position_.x_) {
    return code::outside_grid;
  }

  return code::ok;
}

} // namespace detail

} // namespace dtan

namespace dtan {

/// A clear: the frame it begins starts from the initial state.
struct clear_t {
  friend auto operator==(const clear_t &, const clear_t &) -> bool = default;
};

/// The end of a frame.
struct end_of_frame_t {
  friend auto operator==(const end_of_frame_t &, const end_of_frame_t &)
      -> bool = default;
};

/// A part of a frame, in stream order: a clear, if the frame has one, then
/// each run, then the end of the frame.
using event_t = std::variant<clear_t, block_run_t, text_run_t, end_of_frame_t>;

} // namespace dtan

namespace dtan {

/// The state of the grid (Section 6 of dtan/content.md), event by event.
/// Move-only: it owns the cells.
class composer_t {
public:
  /// The initial state.
  ///
  /// @param h the header of the stream
  /// @return the composer, or the error of a header that breaks a stream
  /// requirement
  static auto create(const header_t &h) -> std::expected<composer_t, error_t> {
    if (const code c = detail::check(h); c != code::ok) {
      return std::unexpected(error_t{c, 0});
    }

    const auto size =
        static_cast<std::size_t>(h.dimensions_.x_ * h.dimensions_.y_);

    return composer_t(h, std::make_unique<cell_t[]>(size), size);
  }

  /// Applies an event. A refused run changes nothing. At an end_of_frame_t,
  /// the state is the one the frame leaves.
  ///
  /// @param e the event
  /// @return nothing, or the error of a run that breaks a stream requirement
  auto apply(const event_t &e) -> std::expected<void, error_t> {
    const code c =
        std::visit([this](const auto &part) -> code { return set(part); }, e);

    if (c != code::ok) {
      return std::unexpected(error_t{c, 0});
    }

    return {};
  }

  /// The cells of the state.
  ///
  /// @return the cells, cell (x, y) at index y * columns + x
  auto cells() const noexcept -> std::span<const cell_t> {
    return {cells_.get(), size_};
  }

private:
  header_t header_;
  std::unique_ptr<cell_t[]> cells_;
  std::size_t size_;

  composer_t(const header_t &h, std::unique_ptr<cell_t[]> cells,
             std::size_t size)
      : header_{h}, cells_{std::move(cells)}, size_{size} {}

  auto set(const clear_t & /*unused*/) -> code {
    std::ranges::fill(writable(), cell_t{});
    return code::ok;
  }

  auto set(const block_run_t &run) -> code {
    const code c = detail::check(header_, run);

    if (c == code::ok) {
      std::size_t i = index(run.position_);

      for (const std::uint8_t block : run.blocks_) {
        cells_[i++].block_ = block;
      }
    }

    return c;
  }

  auto set(const text_run_t &run) -> code {
    const code c = detail::check(header_, run);

    if (c == code::ok) {
      std::size_t i = index(run.position_);

      detail::each_character(run.text_, [&](char32_t character) -> void {
        cells_[i++].character_ = character;
      });
    }

    return c;
  }

  auto set(const end_of_frame_t & /*unused*/) -> code { return code::ok; }

  auto writable() noexcept -> std::span<cell_t> {
    return {cells_.get(), size_};
  }

  auto index(coordinate_2d_t p) const -> std::size_t {
    return static_cast<std::size_t>(p.y_ * header_.dimensions_.x_ + p.x_);
  }
};

} // namespace dtan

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

namespace dtan::detail {

inline constexpr std::uint8_t token_clear = 0x01;
inline constexpr std::uint8_t token_start_of_run = 0x02;
inline constexpr std::uint8_t token_end_of_text = 0xFD;
inline constexpr std::uint8_t token_end_of_blocks = 0xFE;
inline constexpr std::uint8_t token_end_of_stream = 0xFF;
inline constexpr std::uint8_t fourcc[] = {0x64, 0x74, 0x61, 0x6E};

} // namespace dtan::detail

namespace dtan {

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
  /// @return nothing, or INVALID_TEXT if a text run cut short ends inside
  /// a sequence (ERR-5), else TRUNCATED if the stream has not ended, or the
  /// error of the stream
  auto finish() -> std::expected<void, error_t> {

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
  auto stream_header() const noexcept -> const std::optional<header_t> & {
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
  std::optional<error_t> failure_;
  std::optional<header_t> header_;
  header_t fields_{};
  header_field_offset field_offset_{header_field_offset::major};
  detail::leb128_reader_t leb128_;
  std::uint64_t leb128_offset_ = 0;
  bool text_ = false; // the run is in the text layer
  coordinate_2d_t position_{};
  std::uint64_t remaining_ = 0; // octets of the run still to come
  std::vector<std::uint8_t> blocks_;
  std::string text_data_;
  detail::utf8_reader_t utf8_;
  std::uint64_t sequence_offset_ = 0; // of the UTF-8 sequence being read
  std::uint64_t characters_ = 0;      // of the text run so far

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

    case state::block_layer:
      layer(octet, detail::token_end_of_blocks, ended);
      return;

    case state::text_layer:
      layer(octet, detail::token_end_of_text, ended);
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
      fields_.dtan_version_.major_ = value;
      field_offset_ = header_field_offset::minor;
      if (value != spec_major) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::minor:
      fields_.dtan_version_.minor_ = value;
      field_offset_ = header_field_offset::update;
      if (value != spec_minor) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::update:
      fields_.dtan_version_.update_ = value;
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
      state_ = state::block_layer;
      return;

    case detail::token_start_of_run:
    case detail::token_end_of_blocks:
      state_ = state::block_layer;
      layer(octet, detail::token_end_of_blocks, ended);
      return;

    default:
      fail(code::malformed, offset_);
      return;
    }
  }

  // An octet where a run or the end of the layer comes.
  auto layer(std::uint8_t octet, std::uint8_t end,
             std::optional<event_t> &ended) -> void {

    if (octet == detail::token_start_of_run) {
      text_ = state_ == state::text_layer;
      state_ = state::run_x;
    } else if (octet != end) {
      fail(code::malformed, offset_);
    } else if (state_ == state::block_layer) {
      state_ = state::text_layer;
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
      characters_ = 0;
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
    const std::uint64_t room = header_->dimensions_.x_ - position_.x_;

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
      end_run(ended);
    }
  }

  auto end_run(std::optional<event_t> &ended) -> void {
    if (text_) {
      ended = text_run_t{position_, std::move(text_data_)};
      text_data_.clear();
      state_ = state::text_layer;
    } else {
      ended = block_run_t{position_, std::move(blocks_)};
      blocks_.clear();
      state_ = state::block_layer;
    }
  }
};

} // namespace dtan

namespace dtan {

/// Writes a stream: start, then put for each frame, then finish. A call out
/// of that order is refused with OUT_OF_ORDER, and changes nothing.
class encoder_t {
public:
  /// Writes the header. A refused header writes nothing.
  ///
  /// @tparam O the type of the output iterator
  /// @param h the header
  /// @param out where to write
  /// @return out past the octets written, or the error
  template <std::output_iterator<std::byte> O>
  auto start(const header_t &h, O out) -> std::expected<O, error_t> {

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

    out = write_leb128(h.dtan_version_.major_, std::move(out));
    out = write_leb128(h.dtan_version_.minor_, std::move(out));
    out = write_leb128(h.dtan_version_.update_, std::move(out));
    out = write_leb128(h.dimensions_.x_, std::move(out));
    out = write_leb128(h.dimensions_.y_, std::move(out));
    return write_leb128(h.frame_rate_, std::move(out));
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
  auto put(const frame_t &f, O out) -> std::expected<O, error_t> {

    if (state_ != state::started) {
      return refuse(code::out_of_order);
    }

    if (f.clear_) {
      out = write(detail::token_clear, std::move(out));
    }

    for (const block_run_t &run : f.block_layer_) {
      if (const code c = detail::check(header_, run); c != code::ok) {
        state_ = state::failed;
        return refuse(c);
      }

      out = write_run(run.position_, run.blocks_, std::move(out));
    }

    out = write(detail::token_end_of_blocks, std::move(out));

    for (const text_run_t &run : f.text_layer_) {
      if (const code c = detail::check(header_, run); c != code::ok) {
        state_ = state::failed;
        return refuse(c);
      }

      out = write_run(run.position_, run.text_, std::move(out));
    }

    return write(detail::token_end_of_text, std::move(out));
  }

  /// Writes end-of-stream.
  ///
  /// @tparam O the type of the output iterator
  /// @param out where to write
  /// @return out past the octet written, or the error
  template <std::output_iterator<std::byte> O>
  auto finish(O out) -> std::expected<O, error_t> {
    if (state_ != state::started) {
      return refuse(code::out_of_order);
    }
    state_ = state::finished;
    return write(detail::token_end_of_stream, std::move(out));
  }

private:
  enum class state : std::uint8_t { initial, started, finished, failed };

  state state_ = state::initial;
  header_t header_{};
  std::uint64_t written_ = 0;

  auto refuse(code c) const -> std::unexpected<error_t> {
    return std::unexpected(error_t{c, written_});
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
  auto write_run(coordinate_2d_t position, const R &data, O out) -> O {

    out = write(detail::token_start_of_run, std::move(out));
    out = write_leb128(position.x_, std::move(out));
    out = write_leb128(position.y_, std::move(out));
    out = write_leb128(data.size(), std::move(out));

    for (const auto octet : data) {
      out = write(static_cast<std::uint8_t>(octet), std::move(out));
    }

    return out;
  }
};

} // namespace dtan

#endif // DTAN_HPP
