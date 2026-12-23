// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file event.hpp
/// The events of a stream.

#pragma once

#include "frame.hpp"

#include <variant>

namespace dtan {

/// A clear: the frame it begins starts from the initial state.
struct clear_t {
  friend auto operator==(const clear_t &, const clear_t &) -> bool = default;
};

/// The end of a frame.
struct end_of_frame_t {
  friend auto operator==(const end_of_frame_t &, const end_of_frame_t &)
      -> bool = default;
};

/// A part of a frame, in stream order: a clear, if the frame has one, then
/// each run, then the end of the frame.
using event_t = std::variant<clear_t, block_run_t, text_run_t, end_of_frame_t>;

} // namespace dtan
