/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file code.inc
 * The names of the result codes.
 */

#ifndef DTAN_CODE_INC
#define DTAN_CODE_INC

#include <stddef.h>

#include "code.h"

const char *dtan_code_name(enum dtan_code code) {
  switch (code) {
  case DTAN_OK:
    return "OK";
  case DTAN_UNSUPPORTED_VERSION:
    return "UNSUPPORTED_VERSION";
  case DTAN_INVALID_VALUE:
    return "INVALID_VALUE";
  case DTAN_OUTSIDE_GRID:
    return "OUTSIDE_GRID";
  case DTAN_TRUNCATED:
    return "TRUNCATED";
  case DTAN_MALFORMED:
    return "MALFORMED";
  case DTAN_TOO_LARGE:
    return "TOO_LARGE";
  case DTAN_INVALID_TEXT:
    return "INVALID_TEXT";
  }
  return NULL;
}

#endif /* DTAN_CODE_INC */
