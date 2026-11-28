// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor
//
// Reads a stream and prints each frame: one line per row, a cell's
// character, else its block in Braille.
//
// Usage: read <file.dots>

#include <dots.hpp>

#include <array>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <utility>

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
void print(std::span<const dots::cell> cells, std::size_t columns) {
  std::string out;

  for (std::size_t i = 0; i < cells.size(); ++i) {
    const dots::cell &cell = cells[i];

    append_utf8(out, cell.character != 0 ? cell.character
                                         : dots::braille(cell.block));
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

  std::array<std::byte, 4096> buffer;
  dots::decoder decoder;
  std::optional<dots::composer> composer; // once the header is read
  bool first = true;                      // no frame printed yet

  // Feed the file in buffers, up to its end.
  while (file) {
    file.read(reinterpret_cast<char *>(buffer.data()), buffer.size());

    std::span<const std::byte> input(buffer.data(),
                                     static_cast<std::size_t>(file.gcount()));

    while (!input.empty()) {
      auto fed = decoder.feed(input);

      if (!fed) {
        return report(fed.error());
      }
      if (!composer && decoder.stream_header()) {
        auto created = dots::composer::create(*decoder.stream_header());

        if (!created) {
          return report(created.error());
        }
        composer = std::move(*created);
      }
      // Each frame: apply it to the state, print the cells.
      if (fed->completed) {
        if (auto applied = composer->apply(*fed->completed); !applied) {
          return report(applied.error());
        }
        if (!first) {
          std::cout << '\n';
        }
        first = false;
        print(composer->cells(),
              static_cast<std::size_t>(decoder.stream_header()->dimensions.x));
      }
      input = input.subspan(fed->used);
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
