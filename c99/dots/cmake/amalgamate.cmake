# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

# Writes dots.h from the parts in src, starting at src/dots.h:
#
#   cmake -P cmake/amalgamate.cmake            # write dots.h
#   cmake -DCHECK=ON -P cmake/amalgamate.cmake # fail if dots.h differs
#
# The root, src/dots.h, is kept as it is, but for its includes. A quoted
# include is replaced by that part, the first time. A part's lines up to
# its include guard are its preamble: they, and the guard, are dropped.
# The standard includes outside any #if of their file, the guard aside,
# are gathered, once each, in place of the first one of the root; the
# others stay where they are.
#
# Lines are cut with string(FIND), not as a CMake list: a list would split
# them at each semicolon.

cmake_minimum_required(VERSION 3.21)

get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/../src/dots.h ABSOLUTE)
get_filename_component(output ${CMAKE_CURRENT_LIST_DIR}/../dots.h ABSOLUTE)
set(marker "@DOTS_STANDARD_INCLUDES@")

function(add_line line)
  # One blank line at most between blocks.
  get_property(body GLOBAL PROPERTY dots_body)
  if("${line}" STREQUAL "" AND
      ("${body}" STREQUAL "" OR "${body}" MATCHES "\n\n$"))
    return()
  endif()
  set_property(GLOBAL APPEND_STRING PROPERTY dots_body "${line}\n")
endfunction()

function(add_part path)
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

  # preamble, define (the guard's #define next), body, after (the guard).
  set(state preamble)
  set(depth 0)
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

    if(state STREQUAL "preamble" OR state STREQUAL "define")
      if(path STREQUAL root)
        add_line("${line}")
      endif()
      if(state STREQUAL "define")
        if(NOT "${line}" STREQUAL "#define ${guard}")
          message(FATAL_ERROR "No #define ${guard} after #ifndef in ${path}")
        endif()
        set(state body)
      elseif("${line}" MATCHES "^#ifndef ([A-Za-z0-9_]+)$")
        set(guard ${CMAKE_MATCH_1})
        set(state define)
      endif()
      continue()
    endif()
    if(state STREQUAL "after")
      if(path STREQUAL root)
        add_line("${line}")
      elseif(NOT "${line}" STREQUAL "")
        message(FATAL_ERROR "A line after the include guard of ${path}")
      endif()
      continue()
    endif()

    if("${line}" MATCHES "^#include \"([^\"]+)\"")
      add_part(${dir}/${CMAKE_MATCH_1})
      continue()
    endif()
    if("${line}" MATCHES "^#include <[^>]+>" AND depth EQUAL 0)
      set_property(GLOBAL APPEND PROPERTY dots_standard "${line}")
      get_property(body GLOBAL PROPERTY dots_body)
      if(path STREQUAL root AND NOT "${body}" MATCHES "${marker}")
        add_line("${marker}")
      endif()
      continue()
    endif()
    if("${line}" MATCHES "^#[ ]*if")
      math(EXPR depth "${depth} + 1")
    elseif("${line}" MATCHES "^#[ ]*endif")
      if(depth EQUAL 0)
        # The end of the guard. The root's implementation follows it.
        if(path STREQUAL root)
          add_line("${line}")
        else()
          set(state after)
        endif()
        continue()
      endif()
      math(EXPR depth "${depth} - 1")
    endif()
    add_line("${line}")
  endwhile()
  if(NOT state STREQUAL "body" AND NOT state STREQUAL "after")
    message(FATAL_ERROR "No include guard in ${path}")
  endif()
  if(state STREQUAL "body" AND NOT path STREQUAL root)
    message(FATAL_ERROR "No #endif of the include guard in ${path}")
  endif()
endfunction()

add_part(${root})

get_property(standard GLOBAL PROPERTY dots_standard)
get_property(body GLOBAL PROPERTY dots_body)
if(NOT "${body}" MATCHES "${marker}")
  message(FATAL_ERROR "No standard include in ${root}")
endif()
list(REMOVE_DUPLICATES standard)
list(SORT standard)
list(JOIN standard "\n" standard)
string(REPLACE "${marker}" "${standard}" result "${body}")
string(REGEX REPLACE "\n+$" "\n" result "${result}")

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
