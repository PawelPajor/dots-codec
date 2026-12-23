# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

cmake_minimum_required(VERSION 3.21)
project(dtan_stream_c99 VERSION 0.3.2 LANGUAGES C)

include(GNUInstallDirs)

add_library(dtan_c99 INTERFACE)
add_library(dtan::c99 ALIAS dtan_c99)
set_target_properties(dtan_c99 PROPERTIES EXPORT_NAME c99)
target_include_directories(dtan_c99 INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
  include(CMakePackageConfigHelpers)

  set(DTAN_CMAKE_DIR ${CMAKE_INSTALL_DATADIR}/cmake/dtan_stream_c99)
  install(TARGETS dtan_c99 EXPORT dtan_stream_c99)
  install(FILES dtan.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT dtan_stream_c99 NAMESPACE dtan::
    FILE dtan_stream_c99Config.cmake DESTINATION ${DTAN_CMAKE_DIR})
  write_basic_package_version_file(dtan_stream_c99ConfigVersion.cmake
    COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dtan_stream_c99ConfigVersion.cmake
    DESTINATION ${DTAN_CMAKE_DIR})

  # The documentation of dtan.h, built by the docs target.
  find_package(Doxygen)
  if(DOXYGEN_FOUND)
    set(DOXYGEN_EXCLUDE_SYMBOLS dtan_detail_* DTAN_DETAIL_* *_prv prv)
    set(DOXYGEN_WARN_IF_UNDOCUMENTED NO)
    set(DOXYGEN_WARN_AS_ERROR FAIL_ON_WARNINGS)
    set(DOXYGEN_GENERATE_LATEX NO)
    # The logos of the specification; the main page picks the large one
    # matching the theme.
    set(DTAN_LOGO ${CMAKE_CURRENT_SOURCE_DIR}/../../spec/logo)
    set(DOXYGEN_PROJECT_LOGO ${DTAN_LOGO}/dots-pixels-dark.png)
    set(DOXYGEN_HTML_EXTRA_FILES
      ${DTAN_LOGO}/dots-braille-dark.png ${DTAN_LOGO}/dots-braille-light.png)
    set(DOXYGEN_EXAMPLE_PATH ${CMAKE_CURRENT_SOURCE_DIR}/examples)
    doxygen_add_docs(docs dtan.h)
  endif()

  # A program in strict C99, with warnings as errors, using dtan.h.
  function(dtan_strict_c99 target)
    target_link_libraries(${target} PRIVATE dtan::c99)
    set_target_properties(${target} PROPERTIES
      C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4 /WX)
      target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    else()
      target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -pedantic -Werror)
    endif()
  endfunction()

  add_subdirectory(examples)
endif()

if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
  # greatest (https://github.com/silentbicycle/greatest), v1.5.0.
  include(FetchContent)
  FetchContent_Declare(greatest
    URL https://github.com/silentbicycle/greatest/archive/11a6af1919049df502405913da64fb385c219361.tar.gz
    URL_HASH SHA256=e1ddc85dc4892318993e0dee0acf891a123eeff9748c549cc19d5387d73b98e1
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(greatest)

  # tomlc17 (https://github.com/cktan/tomlc17), R261116, to read the
  # .meta files of the validation suite.
  FetchContent_Declare(tomlc17
    URL https://github.com/cktan/tomlc17/archive/bfc5b9cd953daa07d095dc7e893954b2115ee8e0.tar.gz
    URL_HASH SHA256=67b60972577bef40a8cace9e473b2c0f4bcac18503bed57c4686e98936e6e599
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(tomlc17)
  add_library(tomlc17 STATIC ${tomlc17_SOURCE_DIR}/src/tomlc17.c)
  target_include_directories(tomlc17 PUBLIC ${tomlc17_SOURCE_DIR}/src)
  set_target_properties(tomlc17 PROPERTIES C_STANDARD 99)
  if(MSVC)
    target_compile_definitions(tomlc17 PRIVATE _CRT_SECURE_NO_WARNINGS)
  endif()

  # A test program. It builds against the parts, not the generated dtan.h:
  # the package test checks that.
  function(dtan_test name)
    add_executable(${name} tests/${name}.c)
    dtan_strict_c99(${name})
    target_include_directories(${name} BEFORE PRIVATE src)
    target_include_directories(${name} PRIVATE ${greatest_SOURCE_DIR})
  endfunction()

  # Each interface part, compiled on its own: it includes what it uses.
  file(GLOB DTAN_PARTS CONFIGURE_DEPENDS src/*.h)
  set(DTAN_PART_SOURCES "")
  foreach(part IN LISTS DTAN_PARTS)
    get_filename_component(name ${part} NAME_WE)
    set(source ${CMAKE_CURRENT_BINARY_DIR}/parts/${name}.c)
    file(CONFIGURE OUTPUT ${source} CONTENT "#include \"${part}\"\n")
    list(APPEND DTAN_PART_SOURCES ${source})
  endforeach()
  add_library(test_parts OBJECT ${DTAN_PART_SOURCES})
  dtan_strict_c99(test_parts)

  dtan_test(test_unit)

  # The same tests in C++, where dtan.h compiles too.
  enable_language(CXX)
  add_executable(test_unit_cpp tests/test_unit_cpp.cpp)
  target_link_libraries(test_unit_cpp PRIVATE dtan::c99)
  target_include_directories(test_unit_cpp BEFORE PRIVATE src)
  target_include_directories(test_unit_cpp PRIVATE ${greatest_SOURCE_DIR})
  set_target_properties(test_unit_cpp PROPERTIES
    CXX_STANDARD 11 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
  if(MSVC)
    # C4551: greatest marks its functions used with (void)name.
    target_compile_options(test_unit_cpp PRIVATE /W4 /WX /wd4551)
    target_compile_definitions(test_unit_cpp PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(test_unit_cpp PRIVATE -Wall -Wextra -Wshadow -pedantic -Werror)
  endif()

  # The unit tests: one test per SUITE of tests/test_unit.c and
  # language. A name that matches no suite passes silently in greatest,
  # so each must report a pass.
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    tests/test_unit.c)
  file(STRINGS tests/test_unit.c DTAN_UNIT_SUITES
    REGEX "^SUITE\\([a-z0-9_]+\\)")
  foreach(suite IN LISTS DTAN_UNIT_SUITES)
    string(REGEX REPLACE "^SUITE\\(([a-z0-9_]+)\\).*" "\\1" suite "${suite}")
    add_test(NAME unit/${suite} COMMAND test_unit -e -s ${suite})
    add_test(NAME unit-cpp/${suite} COMMAND test_unit_cpp -e -s ${suite})
    set_tests_properties(unit/${suite} unit-cpp/${suite} PROPERTIES
      PASS_REGULAR_EXPRESSION "Pass: [1-9][0-9]*, fail: 0")
  endforeach()

  # The acceptance tests: one test per case of the validation suite.
  # A name that matches no test passes silently in greatest, so each
  # must report one pass.
  set(DTAN_SUITE ${CMAKE_CURRENT_SOURCE_DIR}/../../spec/dtan/validation-suite)
  if(NOT EXISTS ${DTAN_SUITE}/README.md)
    message(FATAL_ERROR "spec/ is empty: run git submodule update --init")
  endif()
  file(GLOB DTAN_METAS CONFIGURE_DEPENDS ${DTAN_SUITE}/*/*.meta)
  set(DTAN_CASES "")
  foreach(meta IN LISTS DTAN_METAS)
    file(RELATIVE_PATH case ${DTAN_SUITE} ${meta})
    string(REGEX REPLACE "\\.meta$" "" case ${case})
    string(APPEND DTAN_CASES "  \"${case}\",\n")
    add_test(NAME acceptance/${case}
      COMMAND test_acceptance -e -t acceptance_${case})
    set_tests_properties(acceptance/${case} PROPERTIES
      PASS_REGULAR_EXPRESSION "Pass: 1, fail: 0")
  endforeach()
  file(CONFIGURE OUTPUT suite.h CONTENT [[
#define DTAN_SUITE_DIR "@DTAN_SUITE@"
static const char *const cases[] = {
@DTAN_CASES@};
]] @ONLY)
  dtan_test(test_acceptance)
  target_include_directories(test_acceptance
    PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
  target_link_libraries(test_acceptance PRIVATE tomlc17)
endif()
