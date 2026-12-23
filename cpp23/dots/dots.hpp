// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file dots.hpp
/// Reader and writer of DOTS streams, in C++23.
///
/// A decoder reads a stream from octets fed to it one by one, and gives it
/// event by event: a clear, a run, the end of a frame. A composer applies the
/// events to the state of the grid. An encoder writes frames to an output
/// iterator.
/// Nothing throws: every failure is an error, in a std::expected. Names in
/// dots::detail are not part of the interface, and may change at any time.

// @htmlonly keeps the "///" of each line: this block is /** */.
/**
 * @mainpage DOTS in C++23
 *
 * @htmlonly
 * <picture>
 *   <source media="(prefers-color-scheme: dark)"
 *           srcset="dots-braille-dark.png">
 *   <img alt="DOTS" src="dots-braille-light.png" style="max-width: 100%">
 * </picture>
 * @endhtmlonly
 *
 * A reader and a writer of
 * [DOTS](https://github.com/PawelPajor/dots-stream) streams in one
 * header, dots.hpp: standard library only.
 *
 * A dots::decoder reads a stream event by event, one run at a time, a
 * dots::composer applies the events to the state of the grid, and a
 * dots::encoder writes frames.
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

#ifndef DOTS_HPP
#define DOTS_HPP

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace dots {

/// The Braille pattern of a block (Section 5 of dots/content.md).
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

} // namespace dots

namespace dots {

/// 2D coordinates (Section 4.4).
struct coordinate_2d {
  std::uint64_t x; ///< the column
  std::uint64_t y; ///< the row

  friend auto operator==(const coordinate_2d &, const coordinate_2d &)
      -> bool = default;
};

} // namespace dots

namespace dots {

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

namespace dots {

/// The major version a stream carries (HDR-1).
inline constexpr std::uint64_t spec_major = 0;

/// The minor version a stream carries (HDR-1).
inline constexpr std::uint64_t spec_minor = 3;

/// A version (Section 4.3).
struct version {
  std::uint64_t major;
  std::uint64_t minor;
  std::uint64_t update;

  friend auto operator==(const version &, const version &) -> bool = default;
};

/// The header of a stream (Section 5).
struct header {
  version dots_version;
  coordinate_2d dimensions; ///< columns, rows
  std::uint64_t frame_rate;

  friend auto operator==(const header &, const header &) -> bool = default;
};

namespace detail {

// The stream requirements of a header.
constexpr auto check(const header &h) -> code {

  if (h.dots_version.major != spec_major ||
      h.dots_version.minor != spec_minor) {
    return code::unsupported_version;
  }

  if (h.dimensions.x == 0 || h.dimensions.y == 0) {
    return code::invalid_value;
  }

  if (h.dimensions.x > (UINT64_MAX / h.dimensions.y)) {
    return code::too_large;
  }

  return code::ok;
}

} // namespace detail

} // namespace dots

namespace dots {

/// A run: blocks from a cell on.
struct run {
  coordinate_2d position;           ///< the cell of the first block
  std::vector<std::uint8_t> blocks; ///< one block per octet

  friend auto operator==(const run &, const run &) -> bool = default;
};

/// A frame, as the stream holds it: what changes, not the state.
struct frame {
  bool clear;            ///< the frame starts with a clear
  std::vector<run> runs; ///< its runs, in stream order

  friend auto operator==(const frame &, const frame &) -> bool = default;
};

namespace detail {

// The stream requirements of a run of a stream with the header h.
constexpr auto check(const header &h, const run &r) -> code {
  const auto [width, height] = h.dimensions;
  const auto [x, y] = r.position;

  if (x >= width || y >= height || r.blocks.size() > width - x) {
    return code::outside_grid;
  }

  return code::ok;
}

} // namespace detail

} // namespace dots

namespace dots {

/// A clear: the frame it begins starts from the initial state.
struct clear {
  friend auto operator==(const clear &, const clear &) -> bool = default;
};

/// The end of a frame.
struct end_of_frame {
  friend auto operator==(const end_of_frame &, const end_of_frame &)
      -> bool = default;
};

/// A part of a frame, in stream order: a clear, if the frame has one, then
/// each run, then the end of the frame.
using event = std::variant<clear, run, end_of_frame>;

} // namespace dots

namespace dots {

/// The state of the grid (Section 6 of dots/content.md), event by event.
/// Move-only: it owns the blocks.
class composer {
public:
  /// The initial state.
  ///
  /// @param h the header of the stream
  /// @return the composer, or the error of a header that breaks a stream
  /// requirement
  static auto create(const header &h) -> std::expected<composer, error> {
    if (const code c = detail::check(h); c != code::ok) {
      return std::unexpected(error{c, 0});
    }

    const auto size = static_cast<std::size_t>(h.dimensions.x * h.dimensions.y);

    return composer(h, std::make_unique<std::uint8_t[]>(size), size);
  }

  /// Applies an event. A refused run changes nothing. At an end_of_frame,
  /// the state is the one the frame leaves.
  ///
  /// @param e the event
  /// @return nothing, or the error of a run that breaks a stream requirement
  auto apply(const event &e) -> std::expected<void, error> {
    const code c =
        std::visit([this](const auto &part) { return set(part); }, e);

    if (c != code::ok) {
      return std::unexpected(error{c, 0});
    }

    return {};
  }

  /// The blocks of the state.
  ///
  /// @return the blocks, that of cell (x, y) at index y * columns + x
  auto blocks() const noexcept -> std::span<const std::uint8_t> {
    return {blocks_.get(), size_};
  }

private:
  header header_;
  std::unique_ptr<std::uint8_t[]> blocks_;
  std::size_t size_;

  composer(const header &h, std::unique_ptr<std::uint8_t[]> blocks,
           std::size_t size)
      : header_{h}, blocks_{std::move(blocks)}, size_{size} {}

  auto set(const clear & /*unused*/) -> code {
    std::ranges::fill(writable(), std::uint8_t{0x00});
    return code::ok;
  }

  auto set(const run &r) -> code {
    const code c = detail::check(header_, r);

    if (c == code::ok) {
      std::ranges::copy(r.blocks, writable().begin() + index(r.position));
    }

    return c;
  }

  auto set(const end_of_frame & /*unused*/) -> code { return code::ok; }

  auto writable() noexcept -> std::span<std::uint8_t> {
    return {blocks_.get(), size_};
  }

  auto index(coordinate_2d p) const -> std::size_t {
    return static_cast<std::size_t>(p.y * header_.dimensions.x + p.x);
  }
};

} // namespace dots

namespace dots::detail {

// The result of giving an octet to an incremental parser.
enum class step : std::uint8_t { more, done, invalid };

} // namespace dots::detail

namespace dots::detail {

// A leb128 (Section 4.1), octet by octet. A value above MAX_VALUE is known
// only once the leb128 ends: an octet sequence that never matches has no
// value (INT-2).
struct leb128_reader {
  std::uint64_t value = 0;
  unsigned shift = 0;
  bool too_large = false;

  constexpr auto put(std::uint8_t octet) -> step {
    const std::uint64_t payload = octet & 0x7F;

    if (shift < 63) {
      value |= payload << shift;
    } else if (shift == 63) {
      too_large = too_large || payload > 1;
      value |= payload << shift;
    } else {
      too_large = too_large || payload != 0;
    }

    if (octet & 0x80) {
      shift = shift < 70 ? shift + 7 : shift;
      return step::more;
    }

    return shift != 0 && octet == 0 ? step::invalid : step::done;
  }
};

} // namespace dots::detail

namespace dots::detail {

inline constexpr std::uint8_t token_clear = 0x01;
inline constexpr std::uint8_t token_start_of_run = 0x02;
inline constexpr std::uint8_t token_end_of_blocks = 0xFE;
inline constexpr std::uint8_t token_end_of_stream = 0xFF;
inline constexpr std::uint8_t fourcc[] = {0x64, 0x6F, 0x74, 0x73};

} // namespace dots::detail

namespace dots {

/// Reads a stream fed octet by octet, in order. Holds one run at most, never
/// a frame.
class decoder {
public:
  /// Reads the next octet of the stream. After end-of-stream, ignores it
  /// (STR-2); after an error, gives the error again.
  ///
  /// @param octet the next octet of the stream
  /// @return the event that ends at this octet, or nothing if none does, or
  /// the error of the stream
  auto feed(std::byte octet) -> std::expected<std::optional<event>, error> {
    std::optional<event> ended;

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
  std::optional<error> failure_;
  std::optional<header> header_;
  header fields_{};
  header_field_offset field_offset_{header_field_offset::major};
  detail::leb128_reader leb128_;
  std::uint64_t leb128_offset_ = 0;
  coordinate_2d position_{};
  std::uint64_t remaining_ = 0; // octets of the run still to come
  std::vector<std::uint8_t> blocks_;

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

  auto step(std::uint8_t octet, std::optional<event> &ended) -> void {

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
      fields_.dots_version.major = value;
      field_offset_ = header_field_offset::minor;
      if (value != spec_major) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::minor:
      fields_.dots_version.minor = value;
      field_offset_ = header_field_offset::update;
      if (value != spec_minor) {
        fail(code::unsupported_version, leb128_offset_);
      }
      return;

    case header_field_offset::update:
      fields_.dots_version.update = value;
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

  auto frame_start(std::uint8_t octet, std::optional<event> &ended) -> void {

    switch (octet) {

    case detail::token_end_of_stream:
      state_ = state::ended;
      return;

    case detail::token_clear:
      ended = clear{};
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
  auto runs(std::uint8_t octet, std::optional<event> &ended) -> void {
    if (octet == detail::token_start_of_run) {
      state_ = state::run_x;
    } else if (octet != detail::token_end_of_blocks) {
      fail(code::malformed, offset_);
    } else {
      ended = end_of_frame{};
      state_ = state::frame_start;
    }
  }

  auto run_field(std::uint64_t value, std::optional<event> &ended) -> void {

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

  auto run_data(std::uint8_t octet, std::optional<event> &ended) -> void {
    if (blocks_.size() >= header_->dimensions.x - position_.x) {
      fail(code::outside_grid, offset_);
      return;
    }

    blocks_.push_back(octet);
    if (--remaining_ == 0) {
      end_run(ended);
    }
  }

  auto end_run(std::optional<event> &ended) -> void {
    ended = run{position_, std::exchange(blocks_, {})};
    state_ = state::runs;
  }
};

} // namespace dots

namespace dots {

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

    out = write_leb128(h.dots_version.major, std::move(out));
    out = write_leb128(h.dots_version.minor, std::move(out));
    out = write_leb128(h.dots_version.update, std::move(out));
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

    for (const run &r : f.runs) {
      if (const code c = detail::check(header_, r); c != code::ok) {
        state_ = state::failed;
        return refuse(c);
      }

      out = write_run(r.position, r.blocks, std::move(out));
    }

    return write(detail::token_end_of_blocks, std::move(out));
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

} // namespace dots

#endif // DOTS_HPP
