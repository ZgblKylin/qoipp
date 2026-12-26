#!/usr/bin/env bash
# Build alpha9 QNA9 codecs, tests, CLI and the comparison harness.
# Writes only bin/qoi-next-research/build-alpha9/.
# Links untouched upstream references: benchmark/qoy_ref.c, benchmark/qoi_ref.cpp,
# benchmark/qoypp_bench_image.cpp (QOI/QOY full-stream baselines).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNA9_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-alpha9}"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
SRC="$ROOT/research/qoi-next/alpha9"
mkdir -p "$BUILD/obj" "$BUILD/logs"
echo "[build-alpha9] root=$ROOT build=$BUILD"
# upstream helper objects (read-only sources in benchmark/third_party)
"$CC" -O2 -std=c99 -I"$ROOT/third_party" -I"$ROOT/benchmark" -c "$ROOT/benchmark/qoy_ref.c" -o "$BUILD/obj/qoy_ref.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" -c "$ROOT/benchmark/qoi_ref.cpp" -o "$BUILD/obj/qoi_ref.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" -I"$SRC" -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$BUILD/obj/qoypp_bench_image.o"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" "$SRC/alpha9_test.cpp" -o "$BUILD/alpha9_test"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/rgb8" "$SRC/alpha9_tool.cpp" -o "$BUILD/alpha9_tool"
"$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$SRC" -I"$ROOT/research/qoi-next/rgb8" -I"$ROOT/include" -I"$ROOT/benchmark" -I"$ROOT/third_party" "$SRC/alpha9_compare.cpp" "$BUILD/obj/qoy_ref.o" "$BUILD/obj/qoi_ref.o" "$BUILD/obj/qoypp_bench_image.o" -o "$BUILD/alpha9_compare"
echo "[build-alpha9] ok: alpha9_test alpha9_tool alpha9_compare"
