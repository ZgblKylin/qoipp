#!/usr/bin/env bash
# Build and run the c99ref11 formal C99 reference verification (WSL/Linux).
# All binaries, temporary streams and logs go under ignored bin/qoi-next-research/build-c99ref11.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_C99REF11_BUILD:-$ROOT/bin/qoi-next-research/build-c99ref11}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD" "$SCRIPT_DIR/results"
cd "$ROOT"

echo "[build] qnref strict C99 (-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror)"
"$CC" -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror "$SCRIPT_DIR/qnref.c" -o "$BUILD/qnref"
echo "[build] read-only RGB8/YUV9 regression CLIs and RGBA11/YUVA11 reference CLIs into our ignored build dir"
"$CXX" -std=c++17 -O2 -DNDEBUG -w research/qoi-next/rgb8/rgb8_cli.cpp -o "$BUILD/rgb8_cli"
"$CXX" -std=c++20 -O2 -DNDEBUG -w research/qoi-next/yuv9/src/yuv9_tool.cpp -o "$BUILD/yuv9_tool"
"$CXX" -O2 -std=c++17 -w research/qoi-next/rgba11/rgba11_tool.cpp -o "$BUILD/rgba11_tool_ref"
"$CXX" -O2 -std=c++17 -w research/qoi-next/yuva11/yuva11_tool.cpp -o "$BUILD/yuva11_tool_ref"

echo "[count] non-blank non-comment lines with module/function breakdown"
python3 "$SCRIPT_DIR/count_lines.py" --functions | tee "$SCRIPT_DIR/results/line_count.txt"

echo "[test] synthetic, RGBA 0x24/YUVA 0x15 all 119 actual streams, legacy RGB/I420 regression, negative checks"
# Default timebox: 5 smallest RGB holdout rows and every 10th I420 row (31/306); new video 14/14.
# Options: QN_RGB_SAMPLE=0 / QN_I420_STRIDE=0 run the unsampled long sweeps. b6/b10 are NOT in the
# default final run; tools/make_variants.py can build tool-layer b6/b10 adapters for optional experiments.
QN_RGB_SAMPLE="${QN_RGB_SAMPLE:-5}" QN_I420_STRIDE="${QN_I420_STRIDE:-10}" \
    python3 "$SCRIPT_DIR/tests/run_tests.py" | tee "$SCRIPT_DIR/results/test_stdout.txt"
