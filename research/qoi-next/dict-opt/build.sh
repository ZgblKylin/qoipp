#!/usr/bin/env bash
# Build the dict-opt correctness test and benchmark into
# bin/qoi-next-research/build-dict-opt.  Usage: build.sh [OPT_FLAGS] [all|test|bench|sweep]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNDO_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-dict-opt}"
OPT="${1:--O2}"
WHAT="${2:-all}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD"
INC=(-I"$ROOT/research/qoi-next/dict-opt" -I"$ROOT/research/qoi-next/prototype" -I"$ROOT/research/qoi-next/single-pass" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "[build] root=$ROOT build=$BUILD opt=$OPT what=$WHAT"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
if [ "$WHAT" = "all" ] || [ "$WHAT" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
      "$ROOT/research/qoi-next/dict-opt/dict_opt_test.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/dict_opt_test"
fi
if [ "$WHAT" = "all" ] || [ "$WHAT" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNDO_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${INC[@]}" \
      "$ROOT/research/qoi-next/dict-opt/dict_opt_bench.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/dict_opt_bench"
fi
if [ "$WHAT" = "all" ] || [ "$WHAT" = "sweep" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
      "$ROOT/research/qoi-next/dict-opt/hash_sweep.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -o "$BUILD/hash_sweep"
fi
echo "[build] ok: $BUILD"
