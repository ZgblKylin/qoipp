#!/usr/bin/env bash
# Build the round-7 W8/GW8 scalar codec tools. Outputs only to
# bin/qoi-next-research/build-rate8/ (override with QN_RATE8_BUILD_DIR).
# Usage: build.sh [OPT]   (default -O2; GCC, C++14, scalar reference code)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_RATE8_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rate8}"
OPT="${1:--O2}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
COMMON=("$OPT" -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
for t in rate8_cli rate8_test rate8_measure rate8_bench rate8_holdout_measure; do
  "$CXX" "${COMMON[@]}" "$SCRIPT_DIR/$t.cpp" -o "$BUILD/$t"
  echo "[build] ok: $BUILD/$t"
done
