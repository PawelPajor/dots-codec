// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file composer.hpp
/// The composer: the state of the grid.

#pragma once

#include "cell.hpp"
#include "coordinate_2d.hpp"
#include "error.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "utf8_reader.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <new>
#include <span>
#include <utility>

namespace dots {

/// The state of the grid (Section 6 of dots-content.md), frame by frame.
/// Move-only: it owns the cells.
class composer {
public:
  /// The initial state.
  ///
  /// @param h the header of the stream
  /// @return the composer, or TOO_LARGE if the cells do not fit in memory,
  /// or the error of a header that breaks a stream requirement
  static auto create(const header &h) -> std::expected<composer, error> {
    if (const code c = detail::check(h); c != code::ok) {
      return std::unexpected(error{c, 0});
    }

    // Cannot overflow: detail::check has returned too_large if it would.
    const std::uint64_t count = h.dimensions.x * h.dimensions.y;

    if (count > SIZE_MAX / sizeof(cell)) {
      return std::unexpected(error{code::too_large, 0});
    }

    const auto size = static_cast<std::size_t>(count);
    std::unique_ptr<cell[]> cells(new (std::nothrow) cell[size]());

    if (!cells) {
      return std::unexpected(error{code::too_large, 0});
    }
    return composer(h, std::move(cells), size);
  }

  /// Applies a frame. A refused frame changes nothing.
  ///
  /// @param f the frame
  /// @return nothing, or the error of a frame that breaks a stream
  /// requirement
  auto apply(const frame &f) -> std::expected<void, error> {
    if (const code c = detail::check(header_, f); c != code::ok) {
      return std::unexpected(error{c, 0});
    }
    if (f.clear) {
      std::ranges::fill(writable(), cell{});
    }
    for (const block_run &run : f.block_layer) {
      std::size_t i = index(run.position);

      for (const std::uint8_t block : run.blocks) {
        cells_[i++].block = block;
      }
    }
    for (const text_run &run : f.text_layer) {
      std::size_t i = index(run.position);

      detail::each_character(
          run.text, [&](char32_t c) -> void { cells_[i++].character = c; });
    }
    return {};
  }

  /// The cells of the state.
  ///
  /// @return the cells, cell (x, y) at index y * columns + x
  auto cells() const noexcept -> std::span<const cell> {
    return {cells_.get(), size_};
  }

private:
  header header_;
  std::unique_ptr<cell[]> cells_;
  std::size_t size_;

  composer(const header &h, std::unique_ptr<cell[]> cells, std::size_t size)
      : header_{h}, cells_{std::move(cells)}, size_{size} {}

  auto writable() noexcept -> std::span<cell> { return {cells_.get(), size_}; }

  auto index(coordinate_2d p) const -> std::size_t {
    return static_cast<std::size_t>(p.y * header_.dimensions.x + p.x);
  }
};

} // namespace dots
