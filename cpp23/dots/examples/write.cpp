// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor
//
// Writes a stream: three frames of blocks on a grid of 16 x 4 cells.
//
// Usage: write <file.dots>

#include <dots.hpp>

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <ostream>

// The standard has no iterator writing std::byte to a file. This makes one:
// std::ostream_iterator<octet_t>.
struct octet_t {
  std::byte value_;

  octet_t(std::byte b) : value_{b} {}
};

static auto operator<<(std::ostream &stream, octet_t o) -> std::ostream & {
  return stream.put(std::to_integer<char>(o.value_));
}

int main(int argc, char **argv) {

  if (argc != 2) {
    std::cerr << "usage: write <file.dots>\n";
    return EXIT_FAILURE;
  }

  const dots::header_t header = {
      {dots::spec_major, dots::spec_minor, 0}, {16, 4}, 10};

  const dots::frame_t frames[] = {
      // Frame 1: four blocks at the top left, two at the bottom right.
      {true, {{{0, 0}, {0xFF, 0xAA, 0x55, 0x0F}}, {{14, 3}, {0x39, 0x47}}}},
      // Frame 2: no runs, it holds the state.
      {false, {}},
      // Frame 3: a clear, then a line of blocks on the second row.
      {true, {{{2, 1}, {0x0F, 0x0F, 0x0F, 0x0F, 0x0F, 0x0F}}}},
  };

  std::ofstream file(argv[1], std::ios::binary);
  if (!file) {
    std::cerr << "cannot open " << argv[1] << '\n';
    return EXIT_FAILURE;
  }

  const std::ostream_iterator<octet_t> out(file);
  dots::encoder_t encoder;

  // Header
  auto written = encoder.start(header, out);

  // Frames
  for (const dots::frame_t &frame : frames) {
    if (!written) {
      break;
    }
    written = encoder.put(frame, out);
  }

  // End of stream
  if (written) {
    written = encoder.finish(out);
  }

  if (!written) {
    std::cerr << "refused: " << dots::code_name(written.error().reason_)
              << '\n';
    return EXIT_FAILURE;
  }

  file.close();
  if (!file) {
    std::cerr << "could not write " << argv[1] << '\n';
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
