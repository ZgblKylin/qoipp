#!/usr/bin/env bash
# Build and run the C99 reference verification suite (WSL/Linux).
# All binaries and temporary streams go under ignored bin/qoi-next-research/build-c99ref.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_C99REF_BUILD:-$ROOT/bin/qoi-next-research/build-c99ref}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD" "$SCRIPT_DIR/results"
cd "$ROOT"

echo "[build] qnref (strict C99: -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror)"
"$CC" -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror "$SCRIPT_DIR/qnref.c" -o "$BUILD/qnref"
echo "[build] rgb8_cli (round-8 C++ reference, read-only source)"
"$CXX" -std=c++17 -O2 -DNDEBUG -w "$ROOT/research/qoi-next/rgb8/rgb8_cli.cpp" -o "$BUILD/rgb8_cli"
echo "[build] yuv9_tool (round-9 C++ reference, read-only source)"
"$CXX" -std=c++20 -O2 -DNDEBUG -w "$ROOT/research/qoi-next/yuv9/src/yuv9_tool.cpp" -o "$BUILD/yuv9_tool"
echo "[build] alpha9_crosscheck (alpha9 C++ headers, read-only)"
"$CXX" -std=c++17 -O2 -w "$SCRIPT_DIR/tests/alpha9_crosscheck.cpp" -o "$BUILD/alpha9_crosscheck"

echo "[count] non-blank non-comment C99 lines"
python3 "$SCRIPT_DIR/count_lines.py" --functions | tee "$SCRIPT_DIR/results/line_count.txt"

echo "[test] synthetic + real + alpha + negative suite"
QN_C99REF_BUILD="$BUILD" python3 "$SCRIPT_DIR/tests/run_tests.py" | tee "$SCRIPT_DIR/results/test_stdout.txt"
