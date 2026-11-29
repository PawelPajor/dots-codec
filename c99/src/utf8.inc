/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file utf8.inc
 * Reads UTF-8 sequences.
 */

#ifndef DOTS_UTF8_INC
#define DOTS_UTF8_INC

#include "utf8.h"

/**
 * The length of a UTF-8 sequence, from its first octet (Section 4 of
 * RFC 3629).
 *
 * @param lead the first octet
 * @return the length, from 1 to 4, or 0 if no sequence starts with lead
 */
static unsigned dots_detail_evt_utf8_length(unsigned char lead) {
  if (lead <= 0x7F) {
    return 1;
  }
  if (lead >= 0xC2 && lead <= 0xDF) {
    return 2;
  }
  if (lead >= 0xE0 && lead <= 0xEF) {
    return 3;
  }
  if (lead >= 0xF0 && lead <= 0xF4) {
    return 4;
  }
  return 0;
}

/**
 * The character of a well-formed UTF-8 sequence.
 *
 * @param octets the sequence
 * @param length its length, from 1 to 4, as dots_detail_evt_utf8_length gives
 * it
 * @return its Unicode scalar value
 */
static uint32_t dots_detail_evt_utf8_decode(const unsigned char *octets,
                                            unsigned length) {
  static const unsigned char lead_bits[DOTS_DETAIL_UTF8_MAX] = {0x7F, 0x1F,
                                                                0x0F, 0x07};
  uint32_t character = octets[0] & lead_bits[length - 1];
  unsigned i;

  for (i = 1; i < length; ++i) {
    character = character << 6 | (octets[i] & 0x3Fu);
  }
  return character;
}

/**
 * Adds one octet to a UTF-8 sequence, well-formed as in Section 4 of
 * RFC 3629 (DEC-3). After a complete sequence, the octet starts a new
 * one.
 *
 * @param utf8 the sequence
 * @param octet the octet
 * @param offset the offset of the octet
 * @return what the octet does to the sequence
 */
static enum dots_detail_evt_utf8_result
dots_detail_evt_utf8_push(struct dots_detail_evt_utf8 *utf8,
                          unsigned char octet, uint64_t offset) {
  unsigned char low = 0x80;
  unsigned char high = 0xBF;

  if (utf8->size == utf8->length) {
    utf8->size = 0;
    utf8->length = dots_detail_evt_utf8_length(octet);
    utf8->offset = offset;
    if (utf8->length == 0) {
      return DOTS_DETAIL_EVT_UTF8_INVALID;
    }
  } else {
    if (utf8->size == 1) {
      switch (utf8->octets[0]) {
      case 0xE0:
        low = 0xA0;
        break;
      case 0xED:
        high = 0x9F;
        break;
      case 0xF0:
        low = 0x90;
        break;
      case 0xF4:
        high = 0x8F;
        break;
      default:
        break;
      }
    }
    if (octet < low || octet > high) {
      return DOTS_DETAIL_EVT_UTF8_INVALID;
    }
  }
  utf8->octets[utf8->size] = octet;
  ++utf8->size;
  return utf8->size < utf8->length ? DOTS_DETAIL_EVT_UTF8_MORE
                                   : DOTS_DETAIL_EVT_UTF8_DONE;
}

#endif /* DOTS_UTF8_INC */
