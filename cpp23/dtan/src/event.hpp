// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file event.hpp
/// The events of a stream.

#pragma once

#include "frame.hpp"

#include <variant>

namespace dtan {

/// A clear: the frame it begins starts from the initial state.
struct clear {
  friend auto operator==(const clear &, const clear &) -> bool = default;
};

/// The end of a frame.
struct end_of_frame {
  friend auto operator==(const end_of_frame &, const end_of_frame &)
      -> bool = default;
};

/// A part of a frame, in stream order: a clear, if the frame has one, then
/// each run, then the end of the frame.
using event = std::variant<clear, block_run, text_run, end_of_frame>;

} // namespace dtan
