// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

#include "dtan.hpp"

#include <catch2/catch_test_macros.hpp>

#include <iterator>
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

const dtan::header sample_header = {{0, 3, 0}, {16, 4}, 10};

auto hello() -> dtan::frame {
  return {true, {{{0, 0}, {0x39, 0xFF}}}, {{{2, 1}, "$0\xE2\x82\xAC"}}};
}

auto encode(const std::vector<dtan::frame> &frames) -> std::vector<std::byte> {
  std::vector<std::byte> out;
  dtan::encoder encoder;

  REQUIRE(encoder.start(sample_header, std::back_inserter(out)));
  for (const dtan::frame &f : frames) {
    REQUIRE(encoder.put(f, std::back_inserter(out)));
  }
  REQUIRE(encoder.finish(std::back_inserter(out)));
  return out;
}

// Feeds input whole, one call after another, and gives each frame.
auto decode(dtan::decoder &decoder, std::span<const std::byte> input)
    -> std::expected<std::vector<dtan::frame>, dtan::error> {
  std::vector<dtan::frame> frames;

  while (!input.empty()) {
    auto got = decoder.feed(input);

    if (!got) {
      return std::unexpected(got.error());
    }
    if (got->completed) {
      frames.push_back(std::move(*got->completed));
    }
    input = input.subspan(got->used);
  }
  return frames;
}

} // namespace

TEST_CASE("round_trip") {
  const std::vector<dtan::frame> frames = {hello(), {false, {}, {}}};
  const std::vector<std::byte> stream = encode(frames);
  dtan::decoder decoder;
  const auto decoded = decode(decoder, stream);

  REQUIRE(decoded.has_value());
  CHECK(*decoded == frames);
  CHECK(decoder.finish().has_value());
  CHECK(decoder.stream_header() == sample_header);
}

TEST_CASE("octet_by_octet") {
  const std::vector<dtan::frame> frames = {hello(), hello()};
  const std::vector<std::byte> stream = encode(frames);
  std::vector<dtan::frame> decoded;
  dtan::decoder decoder;

  for (const std::byte octet : stream) {
    auto got = decoder.feed(std::span(&octet, 1));

    REQUIRE(got.has_value());
    CHECK(got->used == 1);
    if (got->completed) {
      decoded.push_back(std::move(*got->completed));
    }
  }
  CHECK(decoded == frames);
  CHECK(decoder.finish().has_value());
}

TEST_CASE("truncated") {
  std::vector<std::byte> stream = encode({hello()});
  dtan::decoder decoder;

  stream.pop_back(); // end-of-stream
  CHECK(decode(decoder, stream).has_value());
  CHECK(decoder.finish() ==
        std::unexpected(dtan::error{dtan::code::truncated, stream.size()}));
}

TEST_CASE("one_frame_at_a_time") {
  const std::vector<std::byte> stream = encode({hello(), hello()});
  std::vector<std::byte> trailing = stream;
  dtan::decoder decoder;

  trailing.push_back(std::byte{0x42}); // after end-of-stream (STR-2)

  auto first = decoder.feed(trailing);

  REQUIRE(first.has_value());
  CHECK(first->completed == hello());
  CHECK(first->used < stream.size());

  auto second = decoder.feed(std::span(trailing).subspan(first->used));

  REQUIRE(second.has_value());
  CHECK(second->completed == hello());

  const std::span<const std::byte> rest =
      std::span(trailing).subspan(first->used + second->used);
  auto end = decoder.feed(rest);

  REQUIRE(end.has_value());
  CHECK(!end->completed);
  CHECK(end->used == rest.size());
  CHECK(decoder.finish().has_value());
}

TEST_CASE("too_large") {
  // A header of 2^32 columns and 2^32 rows: 2^64 cells (HDR-4).
  const std::uint8_t octets[] = {0x64, 0x74, 0x61, 0x6E, 0x00, 0x03, 0x00,
                                 0x80, 0x80, 0x80, 0x80, 0x10, 0x80, 0x80,
                                 0x80, 0x80, 0x10, 0x00, 0xFF};
  dtan::decoder decoder;
  dtan::encoder encoder;
  std::vector<std::byte> out;

  CHECK(decode(decoder, std::as_bytes(std::span(octets))) ==
        std::unexpected(dtan::error{dtan::code::too_large, 12}));
  CHECK(encoder.start({{0, 3, 0}, {1ULL << 32, 1ULL << 32}, 0},
                      std::back_inserter(out)) ==
        std::unexpected(dtan::error{dtan::code::too_large, 0}));
  CHECK(encoder
            .start({{0, 3, 0}, {1ULL << 32, (1ULL << 32) - 1}, 0},
                   std::back_inserter(out))
            .has_value());
}

TEST_CASE("encoder_refusals") {
  std::vector<std::byte> out;
  dtan::encoder encoder;
  const auto o = std::back_inserter(out);
  const auto refused = [](const auto &result, dtan::code c) -> bool {
    return !result.has_value() && result.error().reason == c;
  };

  CHECK(refused(encoder.put(hello(), o), dtan::code::out_of_order));
  CHECK(refused(encoder.start({{1, 0, 0}, {1, 1}, 0}, o),
                dtan::code::unsupported_version));
  CHECK(refused(encoder.start({{0, 3, 0}, {0, 1}, 0}, o),
                dtan::code::invalid_value));
  CHECK(out.empty());
  CHECK(encoder.start({{0, 3, 0}, {2, 1}, 0}, o).has_value());
  CHECK(refused(encoder.start(sample_header, o), dtan::code::out_of_order));
  CHECK(refused(encoder.put({false, {{{1, 0}, {1, 2}}}, {}}, o),
                dtan::code::outside_grid));
  CHECK(encoder.finish(o).has_value());
  CHECK(refused(encoder.finish(o), dtan::code::out_of_order));
}

TEST_CASE("composer") {
  // The example of Section 6 of dtan/content.md, at cell (3, 0).
  auto created = dtan::composer::create(sample_header);

  REQUIRE(created.has_value());

  dtan::composer &composer = *created;
  const auto at = [&]() -> dtan::cell { return composer.cells()[3]; };

  CHECK(
      composer.apply({false, {{{3, 0}, {0xFF}}}, {{{3, 0}, "A"}}}).has_value());
  CHECK(at() == dtan::cell{U'A', 0xFF});
  CHECK(composer.apply({false, {}, {{{3, 0}, std::string(1, '\0')}}})
            .has_value());
  CHECK(at() == dtan::cell{0, 0xFF});
  CHECK(composer.apply({true, {}, {}}).has_value());
  CHECK(at() == dtan::cell{0, 0});
  CHECK(!composer.apply({false, {}, {{{0, 0}, "\xC0"}}}).has_value());
  CHECK(dtan::composer::create({{0, 3, 0}, {1ULL << 32, 1ULL << 32}, 0}) ==
        std::unexpected(dtan::error{dtan::code::too_large, 0}));
}
