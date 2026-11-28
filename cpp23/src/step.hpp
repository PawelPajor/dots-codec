// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file step.hpp
/// The result of giving an octet to an incremental parser.

#pragma once

#include <cstdint>

namespace dots::detail {

// The result of giving an octet to an incremental parser.
enum class step : std::uint8_t { more, done, invalid };

} // namespace dots::detail
