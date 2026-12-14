cmake_minimum_required(VERSION 3.20)

project(Shiori VERSION 0.2.0 LANGUAGES C)

include(GNUInstallDirs)

# Tests and examples default to ON only when Shiori is the top-level project.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  set(SHIORI_IS_TOP_LEVEL ON)
else()
  set(SHIORI_IS_TOP_LEVEL OFF)
endif()

option(SHIORI_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(SHIORI_BUILD_TESTS "Build the Shiori unit tests" ${SHIORI_IS_TOP_LEVEL})
option(SHIORI_BUILD_EXAMPLES "Build the Shiori examples" ${SHIORI_IS_TOP_LEVEL})
option(SHIORI_BUILD_FUZZ "Build the opt-in mutation fuzz test (label: fuzz)" OFF)

# C17 where CMake knows it (3.21+); CMake 3.20 only knows up to C11.
if(CMAKE_VERSION VERSION_LESS 3.21)
  set(SHIORI_C_STANDARD 11)
else()
  set(SHIORI_C_STANDARD 17)
endif()

# Compiler warnings, applied per target (never leaked to consumers).
function(shiori_set_warnings target)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
    target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    if(SHIORI_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE /WX)
    endif()
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
    if(SHIORI_WARNINGS_AS_ERRORS)
      target_compile_options(${target} PRIVATE -Werror)
    endif()
  endif()
endfunction()

function(shiori_set_standard target)
  set_target_properties(${target} PROPERTIES
    C_STANDARD ${SHIORI_C_STANDARD}
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF)
endfunction()

include(cmake/Dependencies.cmake)

# ---------------------------------------------------------------------------
# Library (static; depends on Irodori only)
# ---------------------------------------------------------------------------
add_library(shiori STATIC
  src/shiori_mem.c
  src/shiori_buf.c
  src/shiori_sanitize.c
  src/shiori_theme.c
  src/shiori_wrap.c
  src/shiori_link.c
  src/shiori_inline.c
  src/shiori_block.c
  src/shiori_flow.c
  src/shiori_doc.c
  src/shiori_render.c)
add_library(Shiori::shiori ALIAS shiori)

target_include_directories(shiori
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(shiori PUBLIC Irodori::irodori)
shiori_set_standard(shiori)
shiori_set_warnings(shiori)

# ---------------------------------------------------------------------------
# Tests (all labelled `unit`; no terminal, no network at run time)
# ---------------------------------------------------------------------------
if(SHIORI_BUILD_TESTS)
  enable_testing()

  foreach(test_name
    api_cases sanitize_cases paragraph_cases heading_cases inline_cases
    wrap_cases theme_cases list_cases quote_cases code_cases rule_cases link_cases doc_cases
    golden_render hostile_cases mem_cases)
    add_executable(${test_name} tests/${test_name}.c)
    target_link_libraries(${test_name} PRIVATE shiori)
    target_include_directories(${test_name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    shiori_set_standard(${test_name})
    shiori_set_warnings(${test_name})
    add_test(NAME ${test_name} COMMAND ${test_name})
    set_tests_properties(${test_name} PROPERTIES LABELS unit)
  endforeach()

  # Keep the version macros in include/shiori/shiori.h in sync with project().
  target_compile_definitions(api_cases PRIVATE
    SHIORI_EXPECTED_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    SHIORI_EXPECTED_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    SHIORI_EXPECTED_VERSION_PATCH=${PROJECT_VERSION_PATCH})

  # Opt-in deterministic mutation fuzzer: a short fixed-seed run by default,
  # longer runs with the SHIORI_FUZZ_ITERATIONS / SHIORI_FUZZ_SEED environment
  # variables (see docs/development.md).
  if(SHIORI_BUILD_FUZZ)
    add_executable(shiori_fuzz tests/shiori_fuzz.c)
    target_link_libraries(shiori_fuzz PRIVATE shiori)
    target_include_directories(shiori_fuzz PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    shiori_set_standard(shiori_fuzz)
    shiori_set_warnings(shiori_fuzz)
    add_test(NAME shiori_fuzz COMMAND shiori_fuzz)
    set_tests_properties(shiori_fuzz PROPERTIES LABELS fuzz)
  endif()
endif()

# ---------------------------------------------------------------------------
# Examples (manual demo; not a CTest test)
# ---------------------------------------------------------------------------
if(SHIORI_BUILD_EXAMPLES)
  add_executable(render_file examples/render_file.c)
  target_link_libraries(render_file PRIVATE shiori)
  shiori_set_standard(render_file)
  shiori_set_warnings(render_file)
endif()

# ---------------------------------------------------------------------------
# Install: static library + public header (top-level builds only)
# ---------------------------------------------------------------------------
if(SHIORI_IS_TOP_LEVEL)
  install(TARGETS shiori
    EXPORT ShioriTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(DIRECTORY include/shiori DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT ShioriTargets
    NAMESPACE Shiori::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Shiori)
endif()
