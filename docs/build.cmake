# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

# Builds the documentation site into build/site, as it is published:
#
#   cmake -P docs/build.cmake
#
# The main landing page, docs/index.md, is at the root. Each language it
# links to, as [Name](<dir>/index.html), has its documentation built by
# <dir>/CMakeLists.txt (target docs) into <dir>/. Needs Doxygen.

cmake_minimum_required(VERSION 3.21)

get_filename_component(root ${CMAKE_CURRENT_LIST_DIR}/.. ABSOLUTE)
set(site ${root}/build/site)

find_program(DOXYGEN doxygen REQUIRED)

file(READ ${root}/docs/index.md index)
# Without the "]" of "](": a CMake list does not split at a ";" after it.
string(REGEX MATCHALL "\\([a-z0-9/]+/index\\.html\\)" links "${index}")
if(NOT links)
  message(FATAL_ERROR "docs/index.md links to no language")
endif()

# Every link checked before anything is built.
set(languages "")
foreach(link IN LISTS links)
  string(REGEX REPLACE "^\\(([a-z0-9/]+)/index\\.html\\)$" "\\1" language "${link}")
  if(NOT EXISTS ${root}/${language}/CMakeLists.txt)
    message(FATAL_ERROR "docs/index.md links to ${language}, which has no "
      "${language}/CMakeLists.txt")
  endif()
  list(APPEND languages ${language})
endforeach()

file(REMOVE_RECURSE ${site})

# The main landing page: docs/Doxyfile writes it to build/site.
execute_process(COMMAND ${DOXYGEN} docs/Doxyfile
  WORKING_DIRECTORY ${root} COMMAND_ERROR_IS_FATAL ANY)

foreach(language IN LISTS languages)
  message(STATUS "Documentation of ${language}")
  set(build ${root}/build/${language})
  execute_process(COMMAND ${CMAKE_COMMAND} -S ${root}/${language} -B ${build}
    -DBUILD_TESTING=OFF COMMAND_ERROR_IS_FATAL ANY)
  execute_process(COMMAND ${CMAKE_COMMAND} --build ${build} --target docs
    COMMAND_ERROR_IS_FATAL ANY)
  file(COPY ${build}/html/ DESTINATION ${site}/${language})
  if(NOT EXISTS ${site}/${language}/index.html)
    message(FATAL_ERROR "No ${site}/${language}/index.html")
  endif()
endforeach()

message(STATUS "Site: ${site}/index.html")
