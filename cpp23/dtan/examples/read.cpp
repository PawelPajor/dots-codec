// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor
//
// Reads a stream and prints each frame: one line per row, a cell's
// character, else its block in Braille.
//
// Usage: read <file.dtan>

#include <dtan.hpp>

#include <cassert>
#include <cstddef>
#include <cstdlib>
#include <expected>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <variant>

namespace {

// Appends a code point in UTF-8.
void append_utf8(std::string &out, char32_t point) {
  if (point < 0x80) {
    out += static_cast<char>(point);
  } else if (point < 0x800) {
    out += static_cast<char>(0xC0 | (point >> 6));
    out += static_cast<char>(0x80 | (point & 0x3F));
  } else if (point < 0x10000) {
    out += static_cast<char>(0xE0 | (point >> 12));
    out += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (point & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (point >> 18));
    out += static_cast<char>(0x80 | ((point >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((point >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (point & 0x3F));
  }
}

// Prints the cells, one line per row.
void print(std::span<const dtan::cell_t> cells, std::size_t columns) {
  std::string out;

  for (std::size_t i = 0; i < cells.size(); ++i) {
    const dtan::cell_t &cell = cells[i];

    append_utf8(out, cell.character_ != 0 ? cell.character_
                                          : dtan::braille(cell.block_));
    if ((i + 1) % columns == 0) {
      out += '\n';
    }
  }
  std::cout << out;
}

// Prints what went wrong.
int report(const dtan::error_t &error) {
  std::cerr << "ill-formed: " << dtan::code_name(error.reason_) << " at offset "
            << error.offset_ << '\n';
  return EXIT_FAILURE;
}

// Feeds the file to the decoder octet by octet, and gives done the result of
// each octet: the event that ends at it, if any. Stops when done returns
// true, at an error, or at the end of the file.
template <class Done>
std::expected<void, dtan::error_t>
feed_until(std::istream &file, dtan::decoder_t &decoder, Done done) {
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
    std::cerr << "usage: read <file.dtan>\n";
    return EXIT_FAILURE;
  }

  std::ifstream file(argv[1], std::ios::binary);

  if (!file) {
    std::cerr << "cannot open " << argv[1] << '\n';
    return EXIT_FAILURE;
  }

  dtan::decoder_t decoder;

  // The header.
  const auto header_read = feed_until(
      file, decoder, [&](const std::optional<dtan::event_t> &) -> bool {
        return decoder.stream_header().has_value();
      });

  if (!header_read) {
    return report(header_read.error());
  }

  // The frames, if the file holds the whole header. The decoder has checked
  // the header and each run, so the composer accepts them.
  if (const std::optional<dtan::header_t> &header = decoder.stream_header()) {
    dtan::composer_t composer = *dtan::composer_t::create(*header);
    const auto columns = static_cast<std::size_t>(header->dimensions_.x_);

    const auto frames_read = feed_until(
        file, decoder, [&](const std::optional<dtan::event_t> &event) -> bool {
          if (event) {
            auto expected = composer.apply(*event);
            assert(expected);
            (void)expected;

            if (std::holds_alternative<dtan::end_of_frame_t>(*event)) {
              std::cout << '\n';
              print(composer.cells(), columns);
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
