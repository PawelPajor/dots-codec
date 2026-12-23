# SPDX-License-Identifier: MIT OR Apache-2.0
# Copyright (c) 2026 Pawel Pajor

cmake_minimum_required(VERSION 3.21)
project(dtan_stream_cpp23 VERSION 0.3.2 LANGUAGES CXX)

include(GNUInstallDirs)

add_library(dtan_cpp23 INTERFACE)
add_library(dtan::cpp23 ALIAS dtan_cpp23)
set_target_properties(dtan_cpp23 PROPERTIES EXPORT_NAME cpp23)
target_compile_features(dtan_cpp23 INTERFACE cxx_std_23)
target_include_directories(dtan_cpp23 INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(PROJECT_IS_TOP_LEVEL)
  include(CTest)
  include(CMakePackageConfigHelpers)

  set(DTAN_CMAKE_DIR ${CMAKE_INSTALL_DATADIR}/cmake/dtan_stream_cpp23)
  install(TARGETS dtan_cpp23 EXPORT dtan_stream_cpp23)
  install(FILES dtan.hpp DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT dtan_stream_cpp23 NAMESPACE dtan::
    FILE dtan_stream_cpp23Config.cmake DESTINATION ${DTAN_CMAKE_DIR})
  write_basic_package_version_file(dtan_stream_cpp23ConfigVersion.cmake
    COMPATIBILITY SameMinorVersion ARCH_INDEPENDENT)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/dtan_stream_cpp23ConfigVersion.cmake
    DESTINATION ${DTAN_CMAKE_DIR})

  find_package(Doxygen)
  if(DOXYGEN_FOUND)
    set(DOXYGEN_EXCLUDE_SYMBOLS dtan::detail)
    set(DOXYGEN_EXTRACT_PRIVATE NO)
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
    doxygen_add_docs(docs dtan.hpp)
  endif()

  # A program in strict C++23, with warnings as errors, using dtan.hpp.
  function(dtan_strict_cpp23 target)
    target_link_libraries(${target} PRIVATE dtan::cpp23)
    set_target_properties(${target} PROPERTIES CXX_EXTENSIONS OFF)
    if(MSVC)
      target_compile_options(${target} PRIVATE /W4 /WX /permissive-)
    else()
      target_compile_options(${target} PRIVATE -Wall -Wextra -Wshadow -pedantic -Werror)
    endif()
  endfunction()

  add_subdirectory(examples)
endif()

if(PROJECT_IS_TOP_LEVEL AND BUILD_TESTING)
  include(FetchContent)

  # Catch2 (https://github.com/catchorg/Catch2), v3.16.1.
  FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/08092139210881f01a34e60c5f2fd6afa0ea4024.tar.gz
    URL_HASH SHA256=c66daf9f31712f673ebdffb074c90b5d7e61ea50adc6a1d2db95e798af027940
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)

  # toml++ (https://github.com/marzer/tomlplusplus), v3.5.1, to read the
  # .meta files of the validation suite.
  FetchContent_Declare(tomlplusplus
    URL https://github.com/marzer/tomlplusplus/archive/efd80e03356af65c7d4e61c56ffb326b34f8d0f4.tar.gz
    URL_HASH SHA256=036275301932ec0991885c59d38e8850a119a219b9dc543101432bbcc1f21207
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(Catch2 tomlplusplus)
  include(${catch2_SOURCE_DIR}/extras/Catch.cmake)

  function(dtan_test name)
    add_executable(${name} tests/${name}.cpp)
    dtan_strict_cpp23(${name})
    # The parts, not the generated dtan.hpp: the package test checks that.
    target_include_directories(${name} BEFORE PRIVATE src)
  endfunction()

  # The unit tests: one test per test case.
  dtan_test(test_dtan)
  target_link_libraries(test_dtan PRIVATE Catch2::Catch2WithMain)
  catch_discover_tests(test_dtan TEST_PREFIX unit/)

  # The acceptance tests: one test per case of the validation suite.
  set(DTAN_SUITE ${CMAKE_CURRENT_SOURCE_DIR}/../../spec/dtan/validation-suite)
  dtan_test(test_acceptance)
  target_link_libraries(test_acceptance PRIVATE tomlplusplus::tomlplusplus)
  file(GLOB DTAN_METAS CONFIGURE_DEPENDS ${DTAN_SUITE}/*/*.meta)
  foreach(meta IN LISTS DTAN_METAS)
    file(RELATIVE_PATH case ${DTAN_SUITE} ${meta})
    string(REGEX REPLACE "\\.meta$" "" case "${case}")
    add_test(NAME acceptance/${case}
      COMMAND test_acceptance ${DTAN_SUITE} ${case})
  endforeach()

  # The examples of the specification, accepted and written again.
  set(DTAN_EXAMPLES ${CMAKE_CURRENT_SOURCE_DIR}/../../spec/dtan/examples)
  file(GLOB DTAN_STREAMS CONFIGURE_DEPENDS ${DTAN_EXAMPLES}/*.dtan)
  foreach(stream IN LISTS DTAN_STREAMS)
    get_filename_component(name ${stream} NAME_WE)
    add_test(NAME example/${name}
      COMMAND test_acceptance ${DTAN_EXAMPLES} ${name})
  endforeach()
endif()
