# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

# The examples: one program per direction.
foreach(name IN ITEMS read write)
  add_executable(example_${name} ${name}.cpp)
  dots_strict_cpp23(example_${name})
endforeach()

if(BUILD_TESTING)
  # The writer writes its stream; the reader reads it and the spec's full
  # example.
  set(DOTS_HI ${CMAKE_CURRENT_BINARY_DIR}/hi.dots)
  add_test(NAME example/write COMMAND example_write ${DOTS_HI})
  set_tests_properties(example/write PROPERTIES FIXTURES_SETUP example_stream)
  add_test(NAME example/read/hi COMMAND example_read ${DOTS_HI})
  set_tests_properties(example/read/hi PROPERTIES
    FIXTURES_REQUIRED example_stream)
  add_test(NAME example/read/full COMMAND example_read
    ${CMAKE_CURRENT_SOURCE_DIR}/../../../spec/dots/examples/full.dots)
endif()
