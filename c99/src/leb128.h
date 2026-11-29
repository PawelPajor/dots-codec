/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file leb128.h
 * The state of a leb128 being read.
 */

#ifndef DOTS_LEB128_H
#define DOTS_LEB128_H

#include <stdbool.h>
#include <stdint.h>

/** A leb128, read one octet at a time. */
struct dots_detail_evt_leb128_reader {
  uint64_t value;  /**< its value, so far */
  uint64_t offset; /**< its offset */
  unsigned shift;  /**< the shift of its next octet; 0 before its first */
  bool too_large;  /**< its value is above MAX_VALUE */
};

/** What an octet does to a leb128. */
enum dots_detail_evt_leb128_reader_result {
  /** the leb128 continues */
  DOTS_DETAIL_EVT_LEB128_READER_MORE,

  /** the leb128 ends: its value is in value */
  DOTS_DETAIL_EVT_LEB128_READER_DONE,

  /** the octet is a 0x00 tail */
  DOTS_DETAIL_EVT_LEB128_READER_MALFORMED,

  /** the leb128 ends, above MAX_VALUE */
  DOTS_DETAIL_EVT_LEB128_READER_TOO_LARGE
};

#endif /* DOTS_LEB128_H */
