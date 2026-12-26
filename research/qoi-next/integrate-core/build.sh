#!/usr/bin/env bash
# Build the integrate-core correctness suite and benchmark into
# bin/qoi-next-research/build-integrate-core (override QN_CORE_BUILD_DIR).
# Usage: build.sh [target]   target: test | bench | all
# Test variants: default (-O2 -mavx2 canonical core), sc (QN_LEAN_NO_SIMD scalar),
# gen (QN_CORE_FORCE_GENERAL=1), nt (QN_ISA_NT=1 -DQN_ISA_NT_MIN_BYTES=0).
# Reference TUs keep the untouched legacy headers: geom = geometry -O2 (no AVX2),
# isa = isa-opt opt_avx2 -O2 -mavx2 (no geometry path), hot = lean-hot encoder.
set -euo pipefail
DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$DIR/../../.." && pwd)"
BUILD="${QN_CORE_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-core}"
REF="$BUILD/ref"
CXX="${CXX:-g++}"
TARGET="${1:-all}"
mkdir -p "$BUILD" "$REF"

# Namespaced copies of the untouched legacy headers (reference only).
sed -e 's/QN_LEAN_DECODE_HPP/QNREF_HOT_DECODE_HPP/g' -e 's/\bqnlean\b/qnhot/g' \
    "$ROOT/research/qoi-next/lean-hot/qn_lean_decode.hpp" > "$REF/qnhot_decode.hpp"
sed -e 's/QN_LEAN_ENCODE_HPP/QNREF_HOT_ENCODE_HPP/g' -e 's/\bqnlean\b/qnhot/g' \
    -e 's|#include "qn_lean_decode.hpp"|#include "qnhot_decode.hpp"|' \
    "$ROOT/research/qoi-next/lean-hot/qn_lean_encode.hpp" > "$REF/qnhot_encode.hpp"
sed -e 's/QN_GEOM_DECODE_HPP/QNREF_GEOM_DECODE_HPP/g' \
    "$ROOT/research/qoi-next/geometry/qn_geom_decode.hpp" > "$REF/qngeom_decode.hpp"
sed -e 's/QN_LEAN_DECODE_HPP/QNREF_ISA_DECODE_HPP/g' -e 's/\bqnlean\b/qnisa/g' \
    "$ROOT/research/qoi-next/isa-opt/qn_isa_decode.hpp" > "$REF/qnisa_decode.hpp"

COMMON=(-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
if [ ! -f "$BUILD/ref_geom_tu.o" ] || [ "$DIR/ref_geom_tu.cpp" -nt "$BUILD/ref_geom_tu.o" ]; then
  "$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$REF" -c "$DIR/ref_geom_tu.cpp" -o "$BUILD/ref_geom_tu.o"
fi
if [ ! -f "$BUILD/ref_isa_tu.o" ] || [ "$DIR/ref_isa_tu.cpp" -nt "$BUILD/ref_isa_tu.o" ]; then
  "$CXX" -O2 -mavx2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$REF" -c "$DIR/ref_isa_tu.cpp" -o "$BUILD/ref_isa_tu.o"
fi
if [ ! -f "$BUILD/ref_hot_tu.o" ] || [ "$DIR/ref_hot_tu.cpp" -nt "$BUILD/ref_hot_tu.o" ]; then
  "$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$REF" -c "$DIR/ref_hot_tu.cpp" -o "$BUILD/ref_hot_tu.o"
fi

build_test() {
  local name="$1"; shift
  local vdir="$BUILD/$name"; mkdir -p "$vdir"
  echo "[build] core_test variant=$name $*"
  "$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "$@" \
      -DQN_CORE_BUILD_FLAGS="\"$* -std=c++14 -DNDEBUG (GCC)\"" -I"$DIR" \
      "$DIR/core_test.cpp" "$BUILD/ref_geom_tu.o" "$BUILD/ref_isa_tu.o" "$BUILD/ref_hot_tu.o" \
      -lm -o "$vdir/core_test"
}

if [ "$TARGET" = "test" ] || [ "$TARGET" = "all" ]; then
  if [ ! -f "$BUILD/default/core_test" ] || [ "$DIR/core_test.cpp" -nt "$BUILD/default/core_test" ] || [ "$DIR/qn_core_decode.hpp" -nt "$BUILD/default/core_test" ] || [ "$DIR/qn_canonical.hpp" -nt "$BUILD/default/core_test" ]; then
    build_test default -mavx2
  fi
  if [ "${QN_CORE_ALL_VARIANTS:-1}" = "1" ]; then
    build_test sc -DQN_LEAN_NO_SIMD
    build_test gen -mavx2 -DQN_CORE_FORCE_GENERAL=1
    build_test nt -mavx2 -DQN_ISA_NT=1 -DQN_ISA_NT_MIN_BYTES=0
  fi
fi
if [ "$TARGET" = "bench" ] || [ "$TARGET" = "all" ]; then
  echo "[build] core_bench (-O2 -mavx2)"
  "$CXX" -O2 -mavx2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$DIR" \
      -I"$ROOT/benchmark" -I"$ROOT/include" \
      -DQN_CORE_BUILD_FLAGS="\"-O2 -mavx2 -std=c++14 -DNDEBUG (GCC)\"" \
      "$DIR/core_bench.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" "$BUILD/ref_geom_tu.o" "$BUILD/ref_isa_tu.o" \
      -lm -o "$BUILD/core_bench"
fi
echo "[build] done target=$TARGET build=$BUILD"
