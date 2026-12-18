/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file code.h
 * Result codes.
 */

#ifndef DOTS_CODE_H
#define DOTS_CODE_H

/** Result codes, with the values of the specification. */
enum dots_code {
  DOTS_OK = 0,
  DOTS_UNSUPPORTED_VERSION = 1,
  DOTS_INVALID_VALUE = 2,
  DOTS_OUTSIDE_GRID = 3,
  DOTS_TRUNCATED = 4,
  DOTS_MALFORMED = 5,
  DOTS_TOO_LARGE = 6,
  DOTS_INVALID_TEXT = 7
};

/**
 * The name of a code, as the specification writes it.
 *
 * @param code a code
 * @return its name, or NULL if the code is unknown
 */
const char *dots_code_name(enum dots_code code);

#endif /* DOTS_CODE_H */
