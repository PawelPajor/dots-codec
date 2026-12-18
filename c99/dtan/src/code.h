/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file code.h
 * Result codes.
 */

#ifndef DTAN_CODE_H
#define DTAN_CODE_H

/** Result codes, with the values of the specification. */
enum dtan_code {
  DTAN_OK = 0,
  DTAN_UNSUPPORTED_VERSION = 1,
  DTAN_INVALID_VALUE = 2,
  DTAN_OUTSIDE_GRID = 3,
  DTAN_TRUNCATED = 4,
  DTAN_MALFORMED = 5,
  DTAN_TOO_LARGE = 6,
  DTAN_INVALID_TEXT = 7
};

/**
 * The name of a code, as the specification writes it.
 *
 * @param code a code
 * @return its name, or NULL if the code is unknown
 */
const char *dtan_code_name(enum dtan_code code);

#endif /* DTAN_CODE_H */
