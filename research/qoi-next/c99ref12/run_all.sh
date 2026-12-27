#!/usr/bin/env bash
# Build and run the c99ref12 final C99 reference checks (WSL/Linux, from anywhere).
# All binaries, temp streams and the 873 baseline copy go under the ignored
# bin/qoi-next-research/build-c99ref12 tree; only small results/logs go to tracked results/.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_C99REF12_BUILD:-$ROOT/bin/qoi-next-research/build-c99ref12}"
CC="${CC:-gcc}"; CXX="${CXX:-g++}"
mkdir -p "$BUILD" "$SCRIPT_DIR/results"
cd "$ROOT"

echo "[build] candidate strict C99"
"$CC" -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror "$SCRIPT_DIR/qnref.c" -o "$BUILD/qnref"
echo "[build] 873-line baseline comparator from read-only c99ref11 and reference tools"
mkdir -p "$BUILD/baseline873/src"
cp research/qoi-next/c99ref11/qoi_next.h "$BUILD/baseline873/qoi_next.h"
cp "$SCRIPT_DIR/qnref.c" "$BUILD/baseline873/src/qnref873.c"
cp "$BUILD/baseline873/qoi_next.h" "$BUILD/baseline873/src/qoi_next.h"
"$CC" -std=c99 -O2 -w "$BUILD/baseline873/src/qnref873.c" -o "$BUILD/qnref873"
"$CXX" -std=c++17 -O2 -DNDEBUG -w research/qoi-next/rgb8/rgb8_cli.cpp -o "$BUILD/rgb8_cli"
"$CXX" -std=c++20 -O2 -DNDEBUG -w research/qoi-next/yuv9/src/yuv9_tool.cpp -o "$BUILD/yuv9_tool"
"$CXX" -std=c++17 -O2 -w research/qoi-next/rgba11/rgba11_tool.cpp -o "$BUILD/rgba11_tool_ref"
"$CXX" -std=c++17 -O2 -w research/qoi-next/yuva11/yuva11_tool.cpp -o "$BUILD/yuva11_tool_ref"

echo "[count] original non-blank, non-comment line counter"
python3 -B "$SCRIPT_DIR/count_lines.py" --functions | tee "$SCRIPT_DIR/results/line_count.txt"

echo "[test] full actual suite: synthetic 470, palette+gap8 16, negative, RGB 59, RGBA/YUVA 119, new25 25+25, video 14, I420 306; qnref873 dual checks"
QN_RGB_SAMPLE=0 QN_I420_STRIDE=0 python3 -B "$SCRIPT_DIR/tests/run_tests.py"
