# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

# The examples: one program per direction.
set(DTAN_EXAMPLES event_read event_write)
foreach(name IN LISTS DTAN_EXAMPLES)
  add_executable(example_${name} ${name}.c)
  dtan_strict_c99(example_${name})
endforeach()

if(BUILD_TESTING)
  # The writer writes its stream; the reader reads it and the spec's
  # full example.
  add_test(NAME example/event_write
    COMMAND example_event_write ${CMAKE_CURRENT_BINARY_DIR}/event.dtan)
  set_tests_properties(example/event_write PROPERTIES
    FIXTURES_SETUP example_streams)
  add_test(NAME example/event_read/event
    COMMAND example_event_read ${CMAKE_CURRENT_BINARY_DIR}/event.dtan)
  set_tests_properties(example/event_read/event PROPERTIES
    FIXTURES_REQUIRED example_streams)
  set(DTAN_FULL ${CMAKE_CURRENT_SOURCE_DIR}/../../../spec/dtan/examples/full.dtan)
  add_test(NAME example/event_read/full COMMAND example_event_read ${DTAN_FULL})
endif()
