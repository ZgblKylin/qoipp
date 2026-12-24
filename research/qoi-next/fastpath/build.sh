#!/usr/bin/env bash
# Build the QOI Next fast-path research microbenchmarks into bin/qoi-next-research/build-fastpath.
# Usage: research/qoi-next/fastpath/build.sh [OPT_FLAGS]
#   OPT_FLAGS defaults to "-O2"; the report primary build is -O2 -DNDEBUG (GCC, WSL x86-64).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNF_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-fastpath}"
OPT="${1:--O2}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
COMMON_INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/research/qoi-next/fastpath" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "[build] root=$ROOT build=$BUILD opt=$OPT"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${COMMON_INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNF_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/fastpath/fastpath_test.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/fastpath_test"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNF_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${COMMON_INC[@]}" \
    "$ROOT/research/qoi-next/fastpath/fastpath_bench.cpp" \
    "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
    "$BUILD/qoi_next_proto.o" -llz4 -lm -o "$BUILD/fastpath_bench"
echo "[build] ok: $BUILD/fastpath_test, $BUILD/fastpath_bench"