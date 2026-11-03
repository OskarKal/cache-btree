cmake_minimum_required(VERSION 3.16)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
  message(FATAL_ERROR "In-source builds are not supported. Configure with cmake -S . -B <build-directory>.")
endif()

project(cache_btree_cache LANGUAGES CXX)

set(cache_btree_CACHE_LINE_SIZE "" CACHE STRING
    "Target L1 data-cache line size in bytes (required for cross-compilation)")
option(cache_btree_BUILD_BENCHMARK "Build the benchmark when its sources are available" ON)
option(cache_btree_ENABLE_SANITIZERS "Enable address and undefined-behavior sanitizers" OFF)
include(CTest)

# Detection is deliberately native-only: host cache information is not evidence
# about a cross-compilation target. An empty override requests detection.
if(NOT cache_btree_CACHE_LINE_SIZE STREQUAL "")
  set(_cache_btree_line_size "${cache_btree_CACHE_LINE_SIZE}")
  set(_cache_btree_line_source "explicit cache_btree_CACHE_LINE_SIZE override")
elseif(CMAKE_CROSSCOMPILING)
  message(FATAL_ERROR
    "Cannot detect the target cache line size while cross-compiling. "
    "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes>.")
elseif(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR
    "Automatic L1 data-cache line detection is only supported on native Linux. "
    "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes>.")
else()
  # Check all available CPU cache records, not just CPU 0, so that a machine
  # reporting different L1 line sizes does not silently select one of them.
  file(GLOB _cache_btree_cache_dirs LIST_DIRECTORIES true
       "/sys/devices/system/cpu/cpu[0-9]*/cache/index[0-9]*")
  set(_cache_btree_detected_line_size "")
  foreach(_cache_btree_cache_dir IN LISTS _cache_btree_cache_dirs)
    if(NOT EXISTS "${_cache_btree_cache_dir}/level" OR NOT EXISTS "${_cache_btree_cache_dir}/type")
      continue()
    endif()
    file(READ "${_cache_btree_cache_dir}/level" _cache_btree_cache_level)
    file(READ "${_cache_btree_cache_dir}/type" _cache_btree_cache_type)
    string(STRIP "${_cache_btree_cache_level}" _cache_btree_cache_level)
    string(STRIP "${_cache_btree_cache_type}" _cache_btree_cache_type)
    if(NOT _cache_btree_cache_level STREQUAL "1" OR
       NOT _cache_btree_cache_type MATCHES "^(Data|Unified)$")
      continue()
    endif()
    if(NOT EXISTS "${_cache_btree_cache_dir}/coherency_line_size")
      message(FATAL_ERROR
        "L1 cache line size is unavailable at ${_cache_btree_cache_dir}. "
        "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes>.")
    endif()
    file(READ "${_cache_btree_cache_dir}/coherency_line_size" _cache_btree_cache_line)
    string(STRIP "${_cache_btree_cache_line}" _cache_btree_cache_line)
    if(_cache_btree_cache_line STREQUAL "")
      message(FATAL_ERROR
        "L1 cache line size is empty at ${_cache_btree_cache_dir}. "
        "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes>.")
    endif()
    if(_cache_btree_detected_line_size STREQUAL "")
      set(_cache_btree_detected_line_size "${_cache_btree_cache_line}")
    elseif(NOT _cache_btree_cache_line STREQUAL _cache_btree_detected_line_size)
      message(FATAL_ERROR
        "Linux sysfs reports inconsistent L1 data-cache line sizes "
        "(${_cache_btree_detected_line_size} and ${_cache_btree_cache_line}). "
        "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes> explicitly.")
    endif()
  endforeach()
  if(_cache_btree_detected_line_size STREQUAL "")
    message(FATAL_ERROR
      "Could not detect an L1 data-cache line size from Linux sysfs. "
      "Set -Dcache_btree_CACHE_LINE_SIZE=<target L1 data-cache line size in bytes>.")
  endif()
  set(_cache_btree_line_size "${_cache_btree_detected_line_size}")
  set(_cache_btree_line_source "native Linux sysfs L1 data/unified cache")
endif()

# Bound the value before CMake arithmetic and the compiler alignment check.
# The minimum permits at least three keys in the planned node layout. The upper
# bound is the maximum extended alignment accepted by common C++ compilers.
if(NOT _cache_btree_line_size MATCHES "^[1-9][0-9]*$")
  message(FATAL_ERROR
    "Invalid cache line size '${_cache_btree_line_size}' from ${_cache_btree_line_source}: "
    "set -Dcache_btree_CACHE_LINE_SIZE to a decimal power of two between 32 and 268435456 bytes.")
endif()
string(LENGTH "${_cache_btree_line_size}" _cache_btree_line_length)
if(_cache_btree_line_length GREATER 9 OR _cache_btree_line_size LESS 32 OR
   _cache_btree_line_size GREATER 268435456)
  message(FATAL_ERROR
    "Unsupported cache line size '${_cache_btree_line_size}' from ${_cache_btree_line_source}: "
    "set -Dcache_btree_CACHE_LINE_SIZE to a decimal power of two between 32 and 268435456 bytes.")
endif()
math(EXPR _cache_btree_power_check "${_cache_btree_line_size} & (${_cache_btree_line_size} - 1)")
if(NOT _cache_btree_power_check EQUAL 0)
  message(FATAL_ERROR
    "Cache line size '${_cache_btree_line_size}' from ${_cache_btree_line_source} is not a power of two. "
    "Set -Dcache_btree_CACHE_LINE_SIZE to a supported power of two in bytes.")
endif()

include(CheckCXXSourceCompiles)
set(_cache_btree_alignment_test "cache_btree_ALIGNMENT_${_cache_btree_line_size}_SUPPORTED")
check_cxx_source_compiles(
  "struct alignas(${_cache_btree_line_size}) Aligned { char value; };\nstatic_assert(alignof(Aligned) == ${_cache_btree_line_size}, \"unsupported alignment\");\nint main() { return 0; }"
  "${_cache_btree_alignment_test}")
if(NOT ${_cache_btree_alignment_test})
  message(FATAL_ERROR
    "The C++ compiler does not support ${_cache_btree_line_size}-byte alignment. "
    "Set -Dcache_btree_CACHE_LINE_SIZE to a supported target cache line size.")
endif()
message(STATUS "cache_btree cache line size: ${_cache_btree_line_size} bytes (${_cache_btree_line_source})")

file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/cache_btree")
configure_file(cmake/config.hpp.in
               "${CMAKE_CURRENT_BINARY_DIR}/generated/cache_btree/config.hpp" @ONLY)

add_library(cache_btree_build_options INTERFACE)
target_compile_features(cache_btree_build_options INTERFACE cxx_std_17)
if(cache_btree_ENABLE_SANITIZERS)
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$")
    message(FATAL_ERROR "cache_btree_ENABLE_SANITIZERS requires a GCC- or Clang-compatible compiler.")
  endif()
  # -fno-sanitize-recover=all makes UBSan terminate instead of printing a
  # diagnostic and continuing, so a sanitizer finding fails ctest.
  target_compile_options(cache_btree_build_options INTERFACE
                         -fsanitize=address,undefined -fno-sanitize-recover=all
                         -fno-omit-frame-pointer)
  target_link_options(cache_btree_build_options INTERFACE -fsanitize=address,undefined)
endif()

# SIMD compile-time ceiling. This never adds -march flags. cache_btree_SIMD=SCALAR
# compiles the library without SSE2/AVX2 code, cache_btree_SIMD=SSE2 compiles SSE2 but
# disables AVX2, and AUTO/AVX2 keep both. Runtime CPU/OS detection still decides
# which compiled backend Auto selects. cache_btree_SIMD_DEFAULT=<TOKEN> is also exported
# publicly for diagnostics.
set(cache_btree_SIMD "AUTO" CACHE STRING
    "SIMD compile-time ceiling and default preference: AUTO, SCALAR, SSE2 or AVX2")
set_property(CACHE cache_btree_SIMD PROPERTY STRINGS AUTO SCALAR SSE2 AVX2)
if(NOT cache_btree_SIMD MATCHES "^(AUTO|SCALAR|SSE2|AVX2)$")
  message(FATAL_ERROR
    "Invalid cache_btree_SIMD value '${cache_btree_SIMD}'. Valid values are: AUTO, SCALAR, SSE2, AVX2.")
endif()
set(_cache_btree_simd_definitions)
if(cache_btree_SIMD STREQUAL "SCALAR")
  list(APPEND _cache_btree_simd_definitions cache_btree_SIMD_SCALAR_ONLY)
elseif(cache_btree_SIMD STREQUAL "SSE2")
  list(APPEND _cache_btree_simd_definitions cache_btree_SIMD_DISABLE_AVX2)
endif()
message(STATUS "cache_btree SIMD ceiling: ${cache_btree_SIMD} (runtime backend selection remains authoritative)")

set(_cache_btree_tree_source "${CMAKE_CURRENT_SOURCE_DIR}/src/cache_tree.cpp")
set(_cache_btree_simd_source "${CMAKE_CURRENT_SOURCE_DIR}/src/simd_search.cpp")
if(EXISTS "${_cache_btree_tree_source}" AND EXISTS "${_cache_btree_simd_source}")
  add_library(cache_btree_cache "${_cache_btree_tree_source}" "${_cache_btree_simd_source}")
  target_link_libraries(cache_btree_cache PUBLIC cache_btree_build_options)
  target_compile_definitions(cache_btree_cache PUBLIC "cache_btree_SIMD_DEFAULT=${cache_btree_SIMD}"
                             PRIVATE ${_cache_btree_simd_definitions})
  target_include_directories(cache_btree_cache PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
  set_target_properties(cache_btree_cache PROPERTIES CXX_EXTENSIONS OFF)
elseif(BUILD_TESTING)
  message(FATAL_ERROR
    "BUILD_TESTING is enabled but the library sources are missing: "
    "${_cache_btree_tree_source} and/or ${_cache_btree_simd_source}.")
else()
  message(STATUS "Skipping cache_btree_cache: src/cache_tree.cpp and/or src/simd_search.cpp not yet available")
endif()

if(BUILD_TESTING)
  if(NOT TARGET cache_btree_cache)
    message(FATAL_ERROR "BUILD_TESTING is enabled but the cache_btree_cache library is unavailable.")
  endif()
  if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cache_tree.cpp")
    message(FATAL_ERROR
      "BUILD_TESTING is enabled but tests/test_cache_tree.cpp is missing.")
  endif()
  add_executable(cache_btree_tests tests/test_cache_tree.cpp)
  target_link_libraries(cache_btree_tests PRIVATE cache_btree_cache)
  set_target_properties(cache_btree_tests PROPERTIES CXX_EXTENSIONS OFF)
  add_test(NAME cache_btree_tests COMMAND cache_btree_tests)
  if(cache_btree_ENABLE_SANITIZERS)
    set_tests_properties(cache_btree_tests PROPERTIES
      ENVIRONMENT "UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1;ASAN_OPTIONS=detect_leaks=1")
  endif()
endif()

if(cache_btree_BUILD_BENCHMARK)
  if(TARGET cache_btree_cache AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/benchmark_both.cpp")
    add_executable(cache_btree_bench benchmark_both.cpp)
    target_link_libraries(cache_btree_bench PRIVATE cache_btree_cache)
    set_target_properties(cache_btree_bench PROPERTIES CXX_EXTENSIONS OFF)
  else()
    message(STATUS "Skipping cache_btree_bench: library and/or benchmark_both.cpp not yet available")
  endif()
endif()
