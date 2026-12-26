#!/usr/bin/env bash
# Build the round-6 integrate-alpha experiment into
# bin/qoi-next-research/build-integrate-alpha (override with QNIA_BUILD_DIR).
# Usage: build.sh [OPT_FLAGS] [target]   target: all | test | bench | interop
#   OPT_FLAGS defaults to "-O2"; primary build: -O2 -std=c++14 -DNDEBUG (GCC, SSE2).
# Old untouched alpha/geometry headers are sed-copied to $BUILD/ref under
# namespaces qnalpha_ref / qngeom_ref; the C99 prototype is compiled as-is.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNIA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-integrate-alpha}"
REF="$BUILD/ref"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
IA="$ROOT/research/qoi-next/integrate-alpha"
ALPHA="$ROOT/research/qoi-next/alpha"
GEOM="$ROOT/research/qoi-next/geometry"
PROTO="$ROOT/research/qoi-next/prototype"
mkdir -p "$BUILD" "$REF"

# Same-process old references (namespaced copies; originals untouched).
sed -e 's/QN_ALPHA_DECODE_HPP/QNAREF_DECODE_HPP/g' -e 's/\bqnalpha\b/qnalpha_ref/g' \
    "$ALPHA/qn_alpha_decode.hpp" > "$REF/qnalpha_ref_decode.hpp"
sed -e 's/QN_ALPHA_ENCODE_HPP/QNAREF_ENCODE_HPP/g' -e 's/\bqnalpha\b/qnalpha_ref/g' \
    -e 's|#include "qn_alpha_decode.hpp"|#include "qnalpha_ref_decode.hpp"|' \
    "$ALPHA/qn_alpha_encode.hpp" > "$REF/qnalpha_ref_encode.hpp"
sed -e 's/QN_GEOM_DECODE_HPP/QNGREF_DECODE_HPP/g' -e 's/\bqngeom\b/qngeom_ref/g' \
    "$GEOM/qn_geom_decode.hpp" > "$REF/qngeom_ref_decode.hpp"
sed -e 's/QN_GEOM_ENCODE_HPP/QNGREF_ENCODE_HPP/g' -e 's/\bqngeom\b/qngeom_ref/g' \
    -e 's|#include "qn_geom_decode.hpp"|#include "qngeom_ref_decode.hpp"|' \
    "$GEOM/qn_geom_encode.hpp" > "$REF/qngeom_ref_encode.hpp"
echo "[build-ia] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"

INC=(-I"$IA" -I"$REF" -I"$PROTO")
COMMON=($OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter)
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ] || [ "$TARGET" = "bench" ]; then
  "$CC" -std=c99 -O2 -DNDEBUG -Wall -Wextra -I"$PROTO" -c "$PROTO/qoi_next_proto.c" -o "$BUILD/qoi_next_proto.o"
  echo "[build-ia] ok: $BUILD/qoi_next_proto.o"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" "${COMMON[@]}" "${INC[@]}" "$IA/integrate_alpha_test.cpp" "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/integrate_alpha_test"
  echo "[build-ia] ok: $BUILD/integrate_alpha_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "interop" ]; then
  "$CXX" "${COMMON[@]}" "${INC[@]}" "$IA/integrate_core_interop_test.cpp" -lm -o "$BUILD/integrate_core_interop_test"
  echo "[build-ia] ok: $BUILD/integrate_core_interop_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" "${COMMON[@]}" "${INC[@]}" -I"$ROOT/benchmark" -I"$ROOT/include" \
      -DQNIA_BUILD_FLAGS="\"$OPT -DNDEBUG -std=c++14 (GCC)\"" \
      "$IA/integrate_alpha_bench.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" -lm -o "$BUILD/integrate_alpha_bench"
  echo "[build-ia] ok: $BUILD/integrate_alpha_bench"
fi
