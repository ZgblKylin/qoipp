#!/usr/bin/env bash
# Build the QOI Next hot-path decoder tests/benchmark into
# bin/qoi-next-research/build-hotpath.  Usage: build.sh [OPT_FLAGS]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNH_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-hotpath}"
OPT="${1:--O2}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
COMMON_INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/research/qoi-next/hotpath" -I"$ROOT/research/qoi-next/fastpath" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "[build] root=$ROOT build=$BUILD opt=$OPT"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${COMMON_INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNF_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/hotpath/hotpath_test.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/hotpath_test"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNF_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/hotpath/hotpath_bench.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -llz4 -lm -o "$BUILD/hotpath_bench"
echo "[build] ok: $BUILD/hotpath_test, $BUILD/hotpath_bench"
