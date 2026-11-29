/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file utf8.h
 * The state of a UTF-8 sequence being read.
 */

#ifndef DOTS_UTF8_H
#define DOTS_UTF8_H

#include <stdint.h>

/** The most octets of a UTF-8 sequence (Section 3 of RFC 3629). */
#define DOTS_DETAIL_UTF8_MAX 4

/**
 * A UTF-8 sequence, read one octet at a time. It is in progress while
 * size < length, and complete when size == length.
 */
struct dots_detail_evt_utf8 {
  unsigned char octets[DOTS_DETAIL_UTF8_MAX]; /**< its octets read */
  unsigned size;                              /**< their number */
  unsigned length; /**< its length, set by its first octet */
  uint64_t offset; /**< its offset */
};

/** What an octet does to a UTF-8 sequence. */
enum dots_detail_evt_utf8_result {
  /** the sequence continues */
  DOTS_DETAIL_EVT_UTF8_MORE,
  /** the sequence ends: it is in octets */
  DOTS_DETAIL_EVT_UTF8_DONE,
  /** the sequence is ill-formed */
  DOTS_DETAIL_EVT_UTF8_INVALID
};

#endif /* DOTS_UTF8_H */
