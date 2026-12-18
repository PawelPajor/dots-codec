/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file leb128.h
 * The state of a leb128 being read.
 */

#ifndef DTAN_LEB128_H
#define DTAN_LEB128_H

#include <stdbool.h>
#include <stdint.h>

/** A leb128, read one octet at a time. */
struct dtan_detail_evt_leb128_reader {
  uint64_t value;  /**< its value, so far */
  uint64_t offset; /**< its offset */
  unsigned shift;  /**< the shift of its next octet; 0 before its first */
  bool too_large;  /**< its value is above MAX_VALUE */
};

/** What an octet does to a leb128. */
enum dtan_detail_evt_leb128_reader_result {
  /** the leb128 continues */
  DTAN_DETAIL_EVT_LEB128_READER_MORE,

  /** the leb128 ends: its value is in value */
  DTAN_DETAIL_EVT_LEB128_READER_DONE,

  /** the octet is a 0x00 tail */
  DTAN_DETAIL_EVT_LEB128_READER_MALFORMED,

  /** the leb128 ends, above MAX_VALUE */
  DTAN_DETAIL_EVT_LEB128_READER_TOO_LARGE
};

#endif /* DTAN_LEB128_H */
