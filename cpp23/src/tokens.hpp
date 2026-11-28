// SPDX-License-Identifier: MIT OR Apache-2.0
// Copyright (c) 2026 Pawel Pajor

/// @file tokens.hpp
/// The tokens and the FourCC of a stream.

#pragma once

#include <cstdint>

namespace dots::detail {

inline constexpr std::uint8_t token_clear = 0x01;
inline constexpr std::uint8_t token_start_of_run = 0x02;
inline constexpr std::uint8_t token_end_of_text = 0xFD;
inline constexpr std::uint8_t token_end_of_blocks = 0xFE;
inline constexpr std::uint8_t token_end_of_stream = 0xFF;
inline constexpr std::uint8_t fourcc[] = {0x64, 0x6F, 0x74, 0x73};

} // namespace dots::detail
