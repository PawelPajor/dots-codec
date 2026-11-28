# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

# Writes dots.hpp from the parts in src, starting at src/dots.hpp:
#
#   cmake -P cmake/amalgamate.cmake            # write dots.hpp
#   cmake -DCHECK=ON -P cmake/amalgamate.cmake # fail if dots.hpp differs
#
# In each part, the lines before `#pragma once` are its preamble: only the
# root's is kept. A quoted include is replaced by that part, the first time;
# the standard includes are gathered, once each, on top.
#
# Lines are cut with string(FIND), not as a CMake list: a list would split
# them at each semicolon.

cmake_minimum_required(VERSION 3.21)

get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/../src/dots.hpp ABSOLUTE)
get_filename_component(output ${CMAKE_CURRENT_LIST_DIR}/../dots.hpp ABSOLUTE)

function(add_part path is_root)
  get_property(seen GLOBAL PROPERTY dots_seen)
  if(path IN_LIST seen)
    return()
  endif()
  set_property(GLOBAL APPEND PROPERTY dots_seen ${path})
  if(NOT EXISTS ${path})
    message(FATAL_ERROR "No such part: ${path}")
  endif()
  get_filename_component(dir ${path} DIRECTORY)
  file(READ ${path} text)
  string(REPLACE "\r" "" text "${text}")

  set(in_preamble TRUE)
  while(NOT "${text}" STREQUAL "")
    string(FIND "${text}" "\n" end)
    if(end EQUAL -1)
      set(line "${text}")
      set(text "")
    else()
      string(SUBSTRING "${text}" 0 ${end} line)
      math(EXPR end "${end} + 1")
      string(SUBSTRING "${text}" ${end} -1 text)
    endif()

    if(in_preamble)
      if("${line}" STREQUAL "#pragma once")
        set(in_preamble FALSE)
      elseif(is_root)
        set_property(GLOBAL APPEND_STRING PROPERTY dots_preamble "${line}\n")
      endif()
      continue()
    endif()
    string(REGEX MATCH "^#include \"([^\"]+)\"" part "${line}")
    if(part)
      add_part(${dir}/${CMAKE_MATCH_1} FALSE)
      continue()
    endif()
    string(REGEX MATCH "^#include <[^>]+>" standard "${line}")
    if(standard)
      set_property(GLOBAL APPEND PROPERTY dots_standard "${standard}")
      continue()
    endif()

    # One blank line at most between blocks.
    get_property(body GLOBAL PROPERTY dots_body)
    if("${line}" STREQUAL "" AND
        ("${body}" STREQUAL "" OR "${body}" MATCHES "\n\n$"))
      continue()
    endif()
    set_property(GLOBAL APPEND_STRING PROPERTY dots_body "${line}\n")
  endwhile()
  if(in_preamble)
    message(FATAL_ERROR "No #pragma once in ${path}")
  endif()
endfunction()

add_part(${root} TRUE)

get_property(preamble GLOBAL PROPERTY dots_preamble)
get_property(standard GLOBAL PROPERTY dots_standard)
get_property(body GLOBAL PROPERTY dots_body)
list(REMOVE_DUPLICATES standard)
list(SORT standard)
list(JOIN standard "\n" standard)
string(REGEX REPLACE "\n+$" "\n" body "${body}")
get_filename_component(name ${output} NAME)
string(MAKE_C_IDENTIFIER ${name} guard)
string(TOUPPER ${guard} guard)

set(result "${preamble}#ifndef ${guard}\n#define ${guard}\n\n${standard}\n\n")
string(APPEND result "${body}\n#endif // ${guard}\n")

if(CHECK)
  file(READ ${output} current)
  string(REPLACE "\r" "" current "${current}")
  if(NOT "${current}" STREQUAL "${result}")
    message(FATAL_ERROR "${output} is not generated from src: run "
      "cmake -P cmake/amalgamate.cmake")
  endif()
else()
  file(WRITE ${output} "${result}")
endif()
