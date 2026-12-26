#!/usr/bin/env bash
# Build the round-8 RGB24 four-mode scalar codec tools.
# Outputs only to bin/qoi-next-research/build-rgb8/ (override with QN_RGB8_BUILD_DIR).
# Usage: build.sh [OPT]   (default -O2; g++, C++17, scalar reference code)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_RGB8_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rgb8}"
OPT="${1:--O2}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
COMMON=("$OPT" -std=c++17 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
for t in rgb8_test rgb8_cli rgb8_measure rgb8_ref rgb8_dump; do
  "$CXX" "${COMMON[@]}" "$SCRIPT_DIR/$t.cpp" -o "$BUILD/$t"
  echo "[build] ok: $BUILD/$t"
done
