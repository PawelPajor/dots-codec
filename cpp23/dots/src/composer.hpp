// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file composer.hpp
/// The composer: the state of the grid.

#pragma once

#include "coordinate_2d.hpp"
#include "error.hpp"
#include "event.hpp"
#include "frame.hpp"
#include "header.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <span>
#include <utility>
#include <variant>

namespace dots {

/// The state of the grid (Section 6 of dots/content.md), event by event.
/// Move-only: it owns the blocks.
class composer {
public:
  /// The initial state.
  ///
  /// @param h the header of the stream
  /// @return the composer, or the error of a header that breaks a stream
  /// requirement
  static auto create(const header &h) -> std::expected<composer, error> {
    if (const code c = detail::check(h); c != code::ok) {
      return std::unexpected(error{c, 0});
    }

    const auto size = static_cast<std::size_t>(h.dimensions.x * h.dimensions.y);

    return composer(h, std::make_unique<std::uint8_t[]>(size), size);
  }

  /// Applies an event. A refused run changes nothing. At an end_of_frame,
  /// the state is the one the frame leaves.
  ///
  /// @param e the event
  /// @return nothing, or the error of a run that breaks a stream requirement
  auto apply(const event &e) -> std::expected<void, error> {
    const code c =
        std::visit([this](const auto &part) { return set(part); }, e);

    if (c != code::ok) {
      return std::unexpected(error{c, 0});
    }

    return {};
  }

  /// The blocks of the state.
  ///
  /// @return the blocks, that of cell (x, y) at index y * columns + x
  auto blocks() const noexcept -> std::span<const std::uint8_t> {
    return {blocks_.get(), size_};
  }

private:
  header header_;
  std::unique_ptr<std::uint8_t[]> blocks_;
  std::size_t size_;

  composer(const header &h, std::unique_ptr<std::uint8_t[]> blocks,
           std::size_t size)
      : header_{h}, blocks_{std::move(blocks)}, size_{size} {}

  auto set(const clear & /*unused*/) -> code {
    std::ranges::fill(writable(), std::uint8_t{0x00});
    return code::ok;
  }

  auto set(const run &r) -> code {
    const code c = detail::check(header_, r);

    if (c == code::ok) {
      std::ranges::copy(r.blocks, writable().begin() + index(r.position));
    }

    return c;
  }

  auto set(const end_of_frame & /*unused*/) -> code { return code::ok; }

  auto writable() noexcept -> std::span<std::uint8_t> {
    return {blocks_.get(), size_};
  }

  auto index(coordinate_2d p) const -> std::size_t {
    return static_cast<std::size_t>(p.y * header_.dimensions.x + p.x);
  }
};

} // namespace dots
