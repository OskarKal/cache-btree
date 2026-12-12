#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$ROOT/build}"
COMPDB="$BUILD_DIR/compile_commands.json"

if ! command -v clang-tidy >/dev/null 2>&1; then
  echo "error: clang-tidy not found in PATH" >&2
  exit 127
fi

if [[ ! -f "$COMPDB" ]]; then
  echo "error: $COMPDB not found." >&2
  echo "Configure CMake with -DCMAKE_EXPORT_COMPILE_COMMANDS=ON first." >&2
  exit 2
fi

mapfile -t SOURCES < <(
  find "$ROOT" \
    -path "$ROOT/.git" -prune -o \
    -path "$ROOT/build*" -prune -o \
    -path "$ROOT/.cache" -prune -o \
    \( -name '*.cpp' -o -name '*.cc' -o -name '*.cxx' \) -print
)

if ((${#SOURCES[@]} == 0)); then
  echo "No C++ source files found."
  exit 0
fi

exec clang-tidy -p "$BUILD_DIR" "${SOURCES[@]}"
