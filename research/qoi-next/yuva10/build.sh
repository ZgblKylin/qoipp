#!/usr/bin/env bash
# Build yuva10 QNA9 v2 codec, tests, CLI and the comparison harness.
# Writes only bin/qoi-next-research/build-yuva10/.
# Links untouched upstream references: benchmark/qoy_ref.c, benchmark/qoypp_bench_image.cpp
# (QOY4/QOY3 full-stream baselines).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${YUVA10_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-yuva10}"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
SRC="$ROOT/research/qoi-next/yuva10"
mkdir -p "$BUILD/obj" "$BUILD/logs"
echo "[build-yuva10] root=$ROOT build=$BUILD"
"$CC" -O2 -std=c99 -I"$ROOT/third_party" -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoy_ref.c" -o "$BUILD/obj/qoy_ref.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$BUILD/obj/qoypp_bench_image.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" "$SRC/yuva10_test.cpp" -o "$BUILD/yuva10_test"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/rgb8" "$SRC/yuva10_tool.cpp" -o "$BUILD/yuva10_tool"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" -I"$ROOT/research/qoi-next/rgb8" "$SRC/yuva10_compare.cpp" "$BUILD/obj/qoy_ref.o" "$BUILD/obj/qoypp_bench_image.o" -o "$BUILD/yuva10_compare"
echo "[build-yuva10] ok: yuva10_test yuva10_tool yuva10_compare"
