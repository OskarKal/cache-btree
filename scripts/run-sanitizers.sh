#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${SANITIZER_BUILD_DIR:-$ROOT/build-sanitizers}"
BUILD_TYPE="${CMAKE_BUILD_TYPE:-Debug}"

if ! command -v cmake >/dev/null 2>&1; then
  echo "error: cmake not found in PATH" >&2
  exit 127
fi

if [[ ! -f "$ROOT/CMakeLists.txt" ]]; then
  echo "error: no top-level CMakeLists.txt found; adapt this script to your build system." >&2
  exit 2
fi

if command -v clang++ >/dev/null 2>&1; then
  CXX="${CXX:-clang++}"
elif command -v g++ >/dev/null 2>&1; then
  CXX="${CXX:-g++}"
else
  echo "error: neither clang++ nor g++ found in PATH" >&2
  exit 127
fi

echo "Configuring sanitizer build in: $BUILD_DIR"
echo "Compiler: $CXX"
cmake -S "$ROOT" -B "$BUILD_DIR" \
  -DCMAKE_CXX_COMPILER="$CXX" \
  -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer"

cmake --build "$BUILD_DIR" --parallel

if ctest --test-dir "$BUILD_DIR" -N | grep -q "Total Tests: 0"; then
  echo "Build succeeded, but CTest reports no registered tests."
  echo "Run the project's test executable manually; do not assume tests ran."
  exit 0
fi

ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=1:strict_string_checks=1}" \
UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}" \
  ctest --test-dir "$BUILD_DIR" --output-on-failure
