// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor
//
// Reads a stream and prints each frame: one line per row, each block
// in Braille.
//
// Usage: read <file.dots>

#include <dots.hpp>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <variant>

namespace {

// Appends the Braille pattern of a block in UTF-8: always 3 octets.
void append_braille(std::string &out, std::uint8_t block) {
  const char32_t point = dots::braille(block);

  out += static_cast<char>(0xE0 | (point >> 12));
  out += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
  out += static_cast<char>(0x80 | (point & 0x3F));
}

// Prints the blocks, one line per row.
void print(std::span<const std::uint8_t> blocks, std::size_t columns) {
  std::string out;

  for (std::size_t i = 0; i < blocks.size(); ++i) {
    append_braille(out, blocks[i]);
    if ((i + 1) % columns == 0) {
      out += '\n';
    }
  }
  std::cout << out;
}

// Prints what went wrong.
int report(const dots::error &error) {
  std::cerr << "ill-formed: " << dots::code_name(error.reason) << " at offset "
            << error.offset << '\n';
  return EXIT_FAILURE;
}

// Feeds the file to the decoder octet by octet, and gives done the result of
// each octet: the event that ends at it, if any. Stops when done returns
// true, at an error, or at the end of the file.
template <class Done>
std::expected<void, dots::error> feed_until(std::istream &file,
                                            dots::decoder &decoder, Done done) {
  for (char octet; file.get(octet);) {
    const auto event = decoder.feed(static_cast<std::byte>(octet));

    if (!event) {
      return std::unexpected(event.error());
    }

    if (done(*event)) {
      break;
    }
  }

  return {};
}

} // namespace

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: read <file.dots>\n";
    return EXIT_FAILURE;
  }

  std::ifstream file(argv[1], std::ios::binary);

  if (!file) {
    std::cerr << "cannot open " << argv[1] << '\n';
    return EXIT_FAILURE;
  }

  dots::decoder decoder;

  // The header.
  const auto header_read = feed_until(
      file, decoder, [&](const std::optional<dots::event> &) -> bool {
        return decoder.stream_header().has_value();
      });

  if (!header_read) {
    return report(header_read.error());
  }

  // The frames, if the file holds the whole header. The decoder has checked
  // the header and each run, so the composer accepts them.
  if (const std::optional<dots::header> &header = decoder.stream_header()) {
    dots::composer composer = *dots::composer::create(*header);
    const auto columns = static_cast<std::size_t>(header->dimensions.x);

    const auto frames_read = feed_until(
        file, decoder, [&](const std::optional<dots::event> &event) -> bool {
          if (event) {
            auto expected = composer.apply(*event);
            assert(expected);
            (void)expected;

            if (std::holds_alternative<dots::end_of_frame>(*event)) {
              std::cout << '\n';
              print(composer.blocks(), columns);
            }
          }

          return false;
        });

    if (!frames_read) {
      return report(frames_read.error());
    }
  }

  if (file.bad()) {
    std::cerr << "cannot read " << argv[1] << '\n';
    return EXIT_FAILURE;
  }

  if (auto end = decoder.finish(); !end) {
    return report(end.error());
  }

  return EXIT_SUCCESS;
}
