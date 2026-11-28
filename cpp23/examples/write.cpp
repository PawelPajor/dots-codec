// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor
//
// Writes a stream: three frames of blocks and text on a grid of 16 x 4
// cells.
//
// Usage: write <file.dots>

#include <dots.hpp>

#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <iterator>
#include <vector>

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: write <file.dots>\n";
    return EXIT_FAILURE;
  }

  const dots::header header = {{dots::spec_major, dots::spec_minor, 0},
                               1, // contains-text
                               {16, 4},
                               10};
  const dots::frame frames[] = {
      // Frame 1: four blocks at the top left, "dots" at the bottom left.
      {true, {{{0, 0}, {0xFF, 0xAA, 0x55, 0x0F}}}, {{{0, 3}, "dots"}}},
      // Frame 2: no runs, it holds the state.
      {false, {}, {}},
      // Frame 3: a clear, then "Hi" and "C++" on the second row.
      {true, {}, {{{1, 1}, "Hi"}, {{5, 1}, "C++"}}},
  };
  std::vector<std::byte> octets;
  dots::encoder encoder;

  // The header, each frame, then end-of-stream.
  auto written = encoder.start(header, std::back_inserter(octets));

  for (const dots::frame &frame : frames) {
    if (!written) {
      break;
    }
    written = encoder.put(frame, std::back_inserter(octets));
  }
  if (written) {
    written = encoder.finish(std::back_inserter(octets));
  }
  if (!written) {
    std::cerr << "refused: " << dots::code_name(written.error().reason) << '\n';
    return EXIT_FAILURE;
  }

  std::ofstream file(argv[1], std::ios::binary);

  file.write(reinterpret_cast<const char *>(octets.data()),
             static_cast<std::streamsize>(octets.size()));
  file.close();
  if (!file) {
    std::cerr << "cannot write " << argv[1] << '\n';
    return EXIT_FAILURE;
  }
  return EXIT_SUCCESS;
}
