/*
 * SPDX-License-Identifier: MIT OR Apache-2.0
 * Copyright (c) 2026 Pawel Pajor
 */

/**
 * @file code.inc
 * The names of the result codes.
 */

#ifndef DOTS_CODE_INC
#define DOTS_CODE_INC

#include <stddef.h>

#include "code.h"

const char *dots_code_name(enum dots_code code) {
  switch (code) {
  case DOTS_OK:
    return "OK";
  case DOTS_UNSUPPORTED_VERSION:
    return "UNSUPPORTED_VERSION";
  case DOTS_INVALID_VALUE:
    return "INVALID_VALUE";
  case DOTS_UNEXPECTED_TEXT:
    return "UNEXPECTED_TEXT";
  case DOTS_OUTSIDE_GRID:
    return "OUTSIDE_GRID";
  case DOTS_TRUNCATED:
    return "TRUNCATED";
  case DOTS_MALFORMED:
    return "MALFORMED";
  case DOTS_TOO_LARGE:
    return "TOO_LARGE";
  case DOTS_INVALID_TEXT:
    return "INVALID_TEXT";
  }
  return NULL;
}

#endif /* DOTS_CODE_INC */
