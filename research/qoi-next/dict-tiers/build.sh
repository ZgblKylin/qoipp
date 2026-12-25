#!/usr/bin/env bash
# Build dict-tiers correctness test and benchmark into
# bin/qoi-next-research/build-dict-tiers.  Usage: build.sh [OPT_FLAGS] [all|test|bench]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNDT_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-dict-tiers}"
OPT="${1:--O2}"
WHAT="${2:-all}"
CC="${CC:-gcc}"
CXX="${CXX:-g++}"
mkdir -p "$BUILD/ref_dict_opt"
# Read-only reference: unchanged dict-opt {2,4} encoder/decoder/hash, copied into
# the build directory (never edited) for byte-parity / interop checks.
cp "$ROOT/research/qoi-next/dict-opt/qn_do_hash.hpp" "$BUILD/ref_dict_opt/"
cp "$ROOT/research/qoi-next/dict-opt/qn_do_decode.hpp" "$BUILD/ref_dict_opt/"
cp "$ROOT/research/qoi-next/dict-opt/qn_do_encode.hpp" "$BUILD/ref_dict_opt/"
INC=(-I"$ROOT/research/qoi-next/dict-tiers" -I"$BUILD/ref_dict_opt" -I"$ROOT/research/qoi-next/lean-hot" -I"$ROOT/research/qoi-next/tiers-fast" -I"$ROOT/research/qoi-next/single-pass" -I"$ROOT/research/qoi-next/prototype" -I"$ROOT/benchmark" -I"$ROOT/include")
echo "[build] root=$ROOT build=$BUILD opt=$OPT what=$WHAT"
"$CC" $OPT -std=c99 -DNDEBUG -Wall -Wextra "${INC[@]}" -c "$ROOT/research/qoi-next/prototype/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
if [ "$WHAT" = "all" ] || [ "$WHAT" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
      "$ROOT/research/qoi-next/dict-tiers/dict_tiers_test.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/dict_tiers_test"
fi
if [ "$WHAT" = "all" ] || [ "$WHAT" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -DQNDT_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" "${INC[@]}" \
      "$ROOT/research/qoi-next/dict-tiers/dict_tiers_bench.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/dict_tiers_bench"
fi
echo "[build] ok: $BUILD"
