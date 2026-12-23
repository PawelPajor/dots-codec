<!--
SPDX-License-Identifier: MIT OR Apache-2.0
Copyright (c) 2026 Pawel Pajor
-->

# cpp23/dots

C++23 port of DOTS: a single header, `dots.hpp`, standard library only, written from the specification.
It needs `std::expected`: GCC 13, or Clang 19 with libstdc++, or later.

A `decoder_t` reads a stream event by event: a clear, a run, the end of a
frame. It holds one run at most, never a frame. A `composer_t` applies the
events to the state of the grid. An `encoder_t` writes frames. Nothing
throws: every failure is a `dots::error_t` in a `std::expected`.

## Reading

```cpp
dots::decoder_t decoder;

for (std::byte octet : ...) { // from a file, a socket, memory
  auto event = decoder.feed(octet);

  if (!event) {
    // event.error(): its code and offset
  } else if (*event) {
    // **event: the clear, run or end_of_frame_t that ended at this octet
  }
}

auto end = decoder.finish(); // TRUNCATED if the stream has not ended
```

`decoder.stream_header()` holds the header once it is read. To show
the frames, apply each event to a composer:

```cpp
auto composer = dots::composer_t::create(*decoder.stream_header());

composer->apply(event); // at an end_of_frame_t, the frame is complete
composer->blocks(); // that of cell (x, y) at y * columns + x
```

## Writing

```cpp
std::vector<std::byte> out;
dots::encoder_t encoder;
const dots::header_t header = {{0, 3, 0}, {16, 4}, 10};

encoder.start(header, std::back_inserter(out));
encoder.put({true, {{{0, 0}, {0x39, 0xFF}}}}, std::back_inserter(out));
encoder.finish(std::back_inserter(out)); // end-of-stream
```

Each run is checked when its turn comes. If one is refused, the runs
before it are already written, and the stream cannot go on.

## Building

```sh
cmake -S . -B build                     # configure
cmake --build build                     # build
ctest --test-dir build                  # test
cmake --install build --prefix install  # install
cmake -S tests/package -B build-package -DCMAKE_PREFIX_PATH="$PWD/install" \
  && cmake --build build-package && ctest --test-dir build-package  # package check
```

## Source

`dots.hpp` is generated from the parts in `src`: edit those, then run

```sh
cmake -P cmake/amalgamate.cmake
```

The tests build against the parts; CI checks that `dots.hpp` is
generated from them.

## Documentation

The documentation of `dots.hpp`, from its Doxygen comments, is at
<https://pawelpajor.github.io/dots-codec/cpp23/dots/>, built from `main`.

With [Doxygen](https://www.doxygen.nl) installed, `cmake --build build --target docs`
writes the documentation of `dots.hpp` to `build/html/index.html`. A
documentation error, such as a `@param` naming no parameter, fails
the build.

## Examples

One program per direction, in [`examples/`](examples/), built with
the project:

| Example                           | Does                                 |
|-----------------------------------|--------------------------------------|
| [`read.cpp`](examples/read.cpp)   | reads a stream and prints each frame |
| [`write.cpp`](examples/write.cpp) | writes a stream of three frames      |

```sh
build/examples/example_write hi.dots  # write a stream
build/examples/example_read hi.dots   # print its frames
```

## Tests

The tests use [Catch2](https://github.com/catchorg/Catch2) and
[toml++](https://github.com/marzer/tomlplusplus), which CMake fetches
when it configures them; the library itself does not depend on them.

```sh
ctest --test-dir build -R '^acceptance/' # one test per case of the validation suite
ctest --test-dir build -R '^unit/'       # one test per test case of tests/test_dots.cpp
ctest --test-dir build -R '^example/'    # the spec's examples, and the programs in examples/
```

---

<a href="https://github.com/PawelPajor/dots-stream/blob/main/logo/README.md">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://raw.githubusercontent.com/PawelPajor/dots-stream/main/logo/dots-logo-dark.svg">
    <img alt="Logo" src="https://raw.githubusercontent.com/PawelPajor/dots-stream/main/logo/dots-logo-light.svg">
  </picture>
</a>
