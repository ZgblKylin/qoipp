#!/usr/bin/env bash
# Build and run the c99ref10 formal C99 reference verification (WSL/Linux).
# All binaries, temporary streams and logs go under ignored bin/qoi-next-research/build-c99ref10.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_C99REF10_BUILD:-$ROOT/bin/qoi-next-research/build-c99ref10}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD" "$SCRIPT_DIR/results"
cd "$ROOT"

echo "[build] qnref strict C99 (-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror)"
"$CC" -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror "$SCRIPT_DIR/qnref.c" -o "$BUILD/qnref"
echo "[build] read-only C++ reference CLIs into our ignored build dir"
"$CXX" -std=c++17 -O2 -DNDEBUG -w research/qoi-next/rgb8/rgb8_cli.cpp -o "$BUILD/rgb8_cli"
"$CXX" -std=c++20 -O2 -DNDEBUG -w research/qoi-next/yuv9/src/yuv9_tool.cpp -o "$BUILD/yuv9_tool"
"$CXX" -std=c++17 -O2 -DNDEBUG -w research/qoi-next/container10/qnc2_tool.cpp -o "$BUILD/qnc2_tool"
"$CXX" -O2 -std=c++14 -DNDEBUG -w -Iresearch/qoi-next/rgba10 -Iresearch/qoi-next/rgb8 research/qoi-next/rgba10/rgba10_tool.cpp -o "$BUILD/rgba10_tool"
"$CXX" -O2 -std=c++14 -DNDEBUG -w -Iresearch/qoi-next/yuva10 -Iresearch/qoi-next/rgb8 research/qoi-next/yuva10/yuva10_tool.cpp -o "$BUILD/yuva10_tool"

echo "[count] non-blank non-comment lines with module/function breakdown"
python3 "$SCRIPT_DIR/count_lines.py" --functions | tee "$SCRIPT_DIR/results/line_count.txt"

echo "[test] synthetic, actual streams, negative checks (writes results/summary.json)"
# Default final profile is time-bounded: 5 smallest real RGB holdout rows and every 10th
# I420 row (31/306). Set QN_RGB_SAMPLE=0 / QN_I420_STRIDE=0 for the long full sweep.
QN_RGBA10_TOOL="$BUILD/rgba10_tool" QN_YUVA10_TOOL="$BUILD/yuva10_tool" QN_C99REF10_BUILD="$BUILD" \
    QN_RGB_SAMPLE="${QN_RGB_SAMPLE:-5}" QN_I420_STRIDE="${QN_I420_STRIDE:-10}" \
    python3 "$SCRIPT_DIR/tests/run_tests.py" | tee "$SCRIPT_DIR/results/test_stdout.txt"