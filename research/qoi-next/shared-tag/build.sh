#!/usr/bin/env bash
# Build the round-3 shared-tag experiment tests and microbenchmark.
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNS_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-shared-tag}"
OPT="${1:--O2}"
TARGET="${2:-all}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
INC=(-I"$ROOT/research/qoi-next/shared-tag" -I"$ROOT/research/qoi-next/prototype" -I"$ROOT/benchmark" -I"$ROOT/include" -isystem "$ROOT/third_party")
FLAGS=(-DQNS_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra -I"$ROOT/research/qoi-next/prototype" \
  -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
"$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -I"$ROOT/benchmark" \
  -c "$ROOT/benchmark/qoypp_bench_image.cpp" -o "$BUILD/qoypp_bench_image.o"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
    "$ROOT/research/qoi-next/shared-tag/sharedtag_test.cpp" "$BUILD/qoypp_bench_image.o" "$BUILD/qoi_next_proto.o" \
    -lm -o "$BUILD/sharedtag_test"
  echo "[build] ok: $BUILD/sharedtag_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
    "$ROOT/research/qoi-next/shared-tag/sharedtag_bench.cpp" "$BUILD/qoypp_bench_image.o" -llz4 \
    -o "$BUILD/sharedtag_bench"
  echo "[build] ok: $BUILD/sharedtag_bench"
fi
