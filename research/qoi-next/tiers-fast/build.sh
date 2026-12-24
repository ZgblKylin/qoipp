#!/usr/bin/env bash
# Build the tiers-fast experimental codec tests and microbenchmark into
# bin/qoi-next-research/build-tiers.  Usage: build.sh [OPT_FLAGS] [target]
#   OPT_FLAGS defaults to "-O2" (primary build: -O2 -DNDEBUG, GCC, WSL x86-64).
#   target: all (default) | test | bench
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNT_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-tiers}"
OPT="${1:--O2}"
TARGET="${2:-all}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
INC=(-I"$ROOT/research/qoi-next/prototype" -I"$ROOT/research/qoi-next/tiers-fast" -I"$ROOT/research/qoi-next/fastpath" -I"$ROOT/benchmark" -I"$ROOT/include")
FLAGS=(-DQNT_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" -DQNT_OPT_FLAGS="\"$OPT\"")
echo "[build] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/tiers-fast/tier_codec_test.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/tier_codec_test"
  echo "[build] ok: $BUILD/tier_codec_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${FLAGS[@]}" "${INC[@]}" \
      "$ROOT/research/qoi-next/tiers-fast/tier_bench.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/tier_bench"
  echo "[build] ok: $BUILD/tier_bench"
fi
