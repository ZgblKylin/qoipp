#!/usr/bin/env bash
# Build the QOI Next strict single-pass decoder tests/benchmark into
# bin/qoi-next-research/build-single-pass.  Usage: build.sh [OPT_FLAGS]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNSP_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-single-pass}"
OPT="${1:--O2}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
COMMON_INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/research/qoi-next/single-pass" -I"$ROOT/research/qoi-next/hotpath" -I"$ROOT/research/qoi-next/fastpath" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "[build] root=$ROOT build=$BUILD opt=$OPT"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${COMMON_INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNSP_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/single-pass/single_pass_test.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/single_pass_test"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNSP_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/single-pass/single_pass_bench.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/single_pass_bench"
echo "[build] ok: $BUILD/single_pass_test, $BUILD/single_pass_bench"
