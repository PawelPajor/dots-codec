/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file leb128.inc
 * Reads and writes leb128s.
 */

#ifndef DOTS_LEB128_INC
#define DOTS_LEB128_INC

#include <stddef.h>

#include "leb128.h"

/**
 * Adds one octet to a leb128 (INT-1). A value above MAX_VALUE is known
 * only at the last octet: before it, a 0x00 tail or the end of the
 * stream makes the octets no leb128 at all.
 *
 * @param leb128 the leb128
 * @param octet the octet
 * @param offset the offset of the octet
 * @return what the octet does to the leb128
 */
static enum dots_detail_evt_leb128_reader_result
dots_detail_evt_leb128_read(struct dots_detail_evt_leb128_reader *leb128,
                            unsigned char octet, uint64_t offset) {
  uint64_t bits = octet & 0x7F;
  enum dots_detail_evt_leb128_reader_result result;

  if (leb128->shift == 0) {
    leb128->offset = offset;
    leb128->value = 0;
    leb128->too_large = false;
  }
  if (leb128->shift < 64) {
    if (leb128->shift == 63 && bits > 1) {
      leb128->too_large = true;
    }
    leb128->value |= bits << leb128->shift;
  } else if (bits != 0) {
    leb128->too_large = true;
  }
  if (octet & 0x80) {
    if (leb128->shift < 64) {
      leb128->shift += 7;
    }
    return DOTS_DETAIL_EVT_LEB128_READER_MORE;
  }
  if (octet == 0 && leb128->shift != 0) {
    return DOTS_DETAIL_EVT_LEB128_READER_MALFORMED;
  }
  result = leb128->too_large ? DOTS_DETAIL_EVT_LEB128_READER_TOO_LARGE
                             : DOTS_DETAIL_EVT_LEB128_READER_DONE;
  leb128->shift = 0;
  return result;
}

/**
 * Writes a leb128 (INT-1), with no 0x00 tail.
 *
 * @param value its value
 * @param[out] out where its octets go: room for 10
 * @return the number of octets written, 1 to 10
 */
static size_t dots_detail_evt_leb128_write(uint64_t value, unsigned char *out) {
  size_t size = 0;

  while (value > 0x7F) {
    out[size] = (unsigned char)((value & 0x7F) | 0x80);
    ++size;
    value >>= 7;
  }
  out[size] = (unsigned char)value;
  return size + 1;
}

#endif /* DOTS_LEB128_INC */
