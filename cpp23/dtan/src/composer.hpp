// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file composer.hpp
/// The composer: the state of the grid.

#pragma once

#include "cell.hpp"
#include "coordinate_2d.hpp"
#include "error.hpp"
#include "event.hpp"
#include "frame.hpp"
#include "header.hpp"
#include "utf8_reader.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>
#include <variant>

namespace dtan {

/// The state of the grid (Section 6 of dtan/content.md), event by event.
/// Move-only: it owns the cells.
class composer_t {
public:
  /// The initial state.
  ///
  /// @param h the header of the stream
  /// @return the composer, or the error of a header that breaks a stream
  /// requirement
  static auto create(const header_t &h) -> std::expected<composer_t, error_t> {
    if (const code c = detail::check(h); c != code::ok) {
      return std::unexpected(error_t{c, 0});
    }

    const auto size =
        static_cast<std::size_t>(h.dimensions_.x_ * h.dimensions_.y_);

    return composer_t(h, std::make_unique<cell_t[]>(size), size);
  }

  /// Applies an event. A refused run changes nothing. At an end_of_frame_t,
  /// the state is the one the frame leaves.
  ///
  /// @param e the event
  /// @return nothing, or the error of a run that breaks a stream requirement
  auto apply(const event_t &e) -> std::expected<void, error_t> {
    const code c =
        std::visit([this](const auto &part) -> code { return set(part); }, e);

    if (c != code::ok) {
      return std::unexpected(error_t{c, 0});
    }

    return {};
  }

  /// The cells of the state.
  ///
  /// @return the cells, cell (x, y) at index y * columns + x
  auto cells() const noexcept -> std::span<const cell_t> {
    return {cells_.get(), size_};
  }

private:
  header_t header_;
  std::unique_ptr<cell_t[]> cells_;
  std::size_t size_;

  composer_t(const header_t &h, std::unique_ptr<cell_t[]> cells,
             std::size_t size)
      : header_{h}, cells_{std::move(cells)}, size_{size} {}

  auto set(const clear_t & /*unused*/) -> code {
    std::ranges::fill(writable(), cell_t{});
    return code::ok;
  }

  auto set(const block_run_t &run) -> code {
    const code c = detail::check(header_, run);

    if (c == code::ok) {
      std::size_t i = index(run.position_);

      for (const std::uint8_t block : run.blocks_) {
        cells_[i++].block_ = block;
      }
    }

    return c;
  }

  auto set(const text_run_t &run) -> code {
    const code c = detail::check(header_, run);

    if (c == code::ok) {
      std::size_t i = index(run.position_);

      detail::each_character(run.text_, [&](char32_t character) -> void {
        cells_[i++].character_ = character;
      });
    }

    return c;
  }

  auto set(const end_of_frame_t & /*unused*/) -> code { return code::ok; }

  auto writable() noexcept -> std::span<cell_t> {
    return {cells_.get(), size_};
  }

  auto index(coordinate_2d_t p) const -> std::size_t {
    return static_cast<std::size_t>(p.y_ * header_.dimensions_.x_ + p.x_);
  }
};

} // namespace dtan
