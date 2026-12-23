// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

#include "dtan.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <iterator>
#include <utility>
#include <vector>

static_assert(dtan::code_name(dtan::code::ok) == "OK");
static_assert(dtan::code_name(dtan::code::invalid_text) == "INVALID_TEXT");
static_assert(dtan::code_name(dtan::code::out_of_order) == "OUT_OF_ORDER");
static_assert(dtan::code_name(dtan::code::too_large) == "TOO_LARGE");
static_assert(dtan::code_name(static_cast<dtan::code>(10)).empty());
static_assert(dtan::braille(0x00) == U'\u2800');
static_assert(dtan::braille(0x39) == U'\u2835'); // Section 5 of dtan/content.md
static_assert(dtan::braille(0xFF) == U'\u28FF');

namespace {

const dtan::header_t sample_header = {{0, 3, 0}, {16, 4}, 10};

auto hello() -> dtan::frame_t {
  return {true, {{{0, 0}, {0x39, 0xFF}}}, {{{2, 1}, "$0\xE2\x82\xAC"}}};
}

auto encode(const std::vector<dtan::frame_t> &frames)
    -> std::vector<std::byte> {
  std::vector<std::byte> out;
  dtan::encoder_t encoder;

  REQUIRE(encoder.start(sample_header, std::back_inserter(out)));
  for (const dtan::frame_t &f : frames) {
    REQUIRE(encoder.put(f, std::back_inserter(out)));
  }
  REQUIRE(encoder.finish(std::back_inserter(out)));
  return out;
}

// An event, and the octets fed when it came.
using timed_event_t = std::pair<std::size_t, dtan::event_t>;

// Feeds input octet by octet, and gives each event.
auto decode(dtan::decoder_t &decoder, std::span<const std::byte> input)
    -> std::expected<std::vector<timed_event_t>, dtan::error_t> {
  std::vector<timed_event_t> events;
  std::size_t count = 0;

  for (const std::byte octet : input) {
    auto got = decoder.feed(octet);

    ++count;
    if (!got) {
      return std::unexpected(got.error());
    }

    if (*got) {
      events.emplace_back(count, std::move(**got));
    }
  }

  return events;
}

} // namespace

TEST_CASE("events_at_their_last_octet") {
  std::vector<std::byte> stream = encode({hello(), {false, {}, {}}});
  const std::vector<timed_event_t> want = {
      {11, dtan::clear_t{}}, // after a header of 10 octets
      {17, dtan::block_run_t{{0, 0}, {0x39, 0xFF}}},
      {27, dtan::text_run_t{{2, 1}, "$0\xE2\x82\xAC"}},
      {28, dtan::end_of_frame_t{}},
      {30, dtan::end_of_frame_t{}}, // a frame without a clear or runs
  };
  dtan::decoder_t decoder;

  stream.push_back(std::byte{0x42}); // after end-of-stream (STR-2)

  const auto decoded = decode(decoder, stream);

  REQUIRE(decoded.has_value());
  CHECK((*decoded == want));
  CHECK(decoder.finish().has_value());
  CHECK(decoder.stream_header() == sample_header);
}

TEST_CASE("truncated") {
  std::vector<std::byte> stream = encode({hello()});
  dtan::decoder_t decoder;

  stream.pop_back(); // end-of-stream
  CHECK(decode(decoder, stream).has_value());
  CHECK(decoder.finish() ==
        std::unexpected(dtan::error_t{dtan::code::truncated, stream.size()}));
}

TEST_CASE("too_large") {
  // A header of 2^32 columns and 2^32 rows: 2^64 cells (HDR-4).
  const std::uint8_t octets[] = {0x64, 0x74, 0x61, 0x6E, 0x00, 0x03, 0x00,
                                 0x80, 0x80, 0x80, 0x80, 0x10, 0x80, 0x80,
                                 0x80, 0x80, 0x10, 0x00, 0xFF};
  dtan::decoder_t decoder;
  dtan::encoder_t encoder;
  std::vector<std::byte> out;

  CHECK(decode(decoder, std::as_bytes(std::span(octets))) ==
        std::unexpected(dtan::error_t{dtan::code::too_large, 12}));
  CHECK(encoder.start({{0, 3, 0}, {1ULL << 32, 1ULL << 32}, 0},
                      std::back_inserter(out)) ==
        std::unexpected(dtan::error_t{dtan::code::too_large, 0}));
  CHECK(encoder
            .start({{0, 3, 0}, {1ULL << 32, (1ULL << 32) - 1}, 0},
                   std::back_inserter(out))
            .has_value());
}

TEST_CASE("encoder_refusals") {
  std::vector<std::byte> out;
  dtan::encoder_t encoder;
  const auto o = std::back_inserter(out);
  const auto refused = [](const auto &result, dtan::code c) -> bool {
    return !result.has_value() && result.error().reason_ == c;
  };

  CHECK(refused(encoder.put(hello(), o), dtan::code::out_of_order));
  CHECK(refused(encoder.start({{1, 0, 0}, {1, 1}, 0}, o),
                dtan::code::unsupported_version));
  CHECK(refused(encoder.start({{0, 3, 0}, {0, 1}, 0}, o),
                dtan::code::invalid_value));
  CHECK(out.empty());
  CHECK(encoder.start({{0, 3, 0}, {2, 1}, 0}, o).has_value());
  CHECK(refused(encoder.start(sample_header, o), dtan::code::out_of_order));

  // The second run is refused: the first is written, and the stream ends.
  const std::size_t header_size = out.size();

  CHECK(refused(encoder.put({false, {{{0, 0}, {7}}, {{1, 0}, {1, 2}}}, {}}, o),
                dtan::code::outside_grid));
  CHECK(out.size() == header_size + 5);
  CHECK(std::to_integer<int>(out.back()) == 7);
  CHECK(refused(encoder.put({false, {}, {}}, o), dtan::code::out_of_order));
  CHECK(refused(encoder.finish(o), dtan::code::out_of_order));
}

TEST_CASE("composer") {
  // The example of Section 6 of dtan/content.md, at cell (3, 0).
  auto created = dtan::composer_t::create(sample_header);

  REQUIRE(created.has_value());

  dtan::composer_t &composer = *created;
  const auto at = [&]() -> dtan::cell_t { return composer.cells()[3]; };

  CHECK(composer.apply(dtan::block_run_t{{3, 0}, {0xFF}}).has_value());
  CHECK(composer.apply(dtan::text_run_t{{3, 0}, "A"}).has_value());
  CHECK(at() == dtan::cell_t{U'A', 0xFF});
  CHECK(composer.apply(dtan::end_of_frame_t{}).has_value());
  CHECK(at() == dtan::cell_t{U'A', 0xFF});
  CHECK(composer.apply(dtan::text_run_t{{3, 0}, std::string(1, '\0')})
            .has_value());
  CHECK(at() == dtan::cell_t{0, 0xFF});
  CHECK(!composer.apply(dtan::text_run_t{{3, 0}, "B\xC0"}).has_value());
  CHECK(
      !composer
           .apply(dtan::block_run_t{{3, 0},
                                    {0x39, 0x39, 0x39, 0x39, 0x39, 0x39, 0x39,
                                     0x39, 0x39, 0x39, 0x39, 0x39, 0x39, 0x39}})
           .has_value());
  CHECK(at() == dtan::cell_t{0, 0xFF}); // a refused run changes nothing
  CHECK(composer.apply(dtan::clear_t{}).has_value());
  CHECK(at() == dtan::cell_t{0, 0});
  CHECK(dtan::composer_t::create({{0, 3, 0}, {1ULL << 32, 1ULL << 32}, 0}) ==
        std::unexpected(dtan::error_t{dtan::code::too_large, 0}));
}
