#!/usr/bin/env bash
# Build the isa-opt variants into bin/qoi-next-research/build-isa-opt.
# Usage: build.sh <variant> <target>     target: all | test | bench
#   variant: base_sse2 | mssse3_flags | mavx2_flags | opt_sse2 | opt_ssse3 |
#            opt_avx2 | opt_avx2_d1 | opt_avx2_d2 | ... (see VARIANT_* below)
# Each variant gets its own include shim (qn_lean_decode.hpp -> chosen decoder)
# and its own benchmark/test binary.  The benchmark links a separate -O2 SSE2
# baseline TU generated from the frozen untouched lean-hot decoder.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_ISA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-isa-opt}"
VARIANT="${1:-base_sse2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
BASE_DIR="$BUILD/base_include"
REF="$BUILD/ref"
mkdir -p "$BUILD" "$REF" "$BASE_DIR"
if [ ! -f "$REF/qn_lean_ref_decode.hpp" ]; then
  sed -e 's/QN_LEAN_DECODE_HPP/QN_LEAN_REF_DECODE_HPP/g' -e 's/\bqnlean\b/qnlean_ref/g' \
      "$ROOT/research/qoi-next/lean-tiers/qn_lean_decode.hpp" > "$REF/qn_lean_ref_decode.hpp"
  sed -e 's/QN_LEAN_ENCODE_HPP/QN_LEAN_REF_ENCODE_HPP/g' -e 's/\bqnlean\b/qnlean_ref/g' \
      -e 's|#include "qn_lean_decode.hpp"|#include "qn_lean_ref_decode.hpp"|' \
      "$ROOT/research/qoi-next/lean-tiers/qn_lean_encode.hpp" > "$REF/qn_lean_ref_encode.hpp"
fi
if [ ! -f "$REF/qnbase_decode.hpp" ]; then
  sed -e 's/QN_LEAN_DECODE_HPP/QN_BASE_DECODE_HPP/g' -e 's/\bqnlean\b/qnbase/g' \
      "$ROOT/research/qoi-next/isa-opt/qn_lean_base_decode.hpp" > "$REF/qnbase_decode.hpp"
fi
if [ ! -f "$BUILD/base_decode_tu.o" ] || [ "$ROOT/research/qoi-next/isa-opt/base_decode_tu.cpp" -nt "$BUILD/base_decode_tu.o" ] || [ "$REF/qnbase_decode.hpp" -nt "$BUILD/base_decode_tu.o" ]; then
  "$CXX" -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I"$REF" -c \
      "$ROOT/research/qoi-next/isa-opt/base_decode_tu.cpp" -o "$BUILD/base_decode_tu.o"
fi
VDIR="$BUILD/$VARIANT"
INC="$VDIR/include"
mkdir -p "$VDIR" "$INC"
HEADER_KIND="isa"
MAIN_HEADER="$ROOT/research/qoi-next/isa-opt/qn_isa_decode.hpp"
OPT="-O2"
EXTRA=()
case "$VARIANT" in
  base_sse2)      HEADER_KIND="base"; MAIN_HEADER="$ROOT/research/qoi-next/isa-opt/qn_lean_base_decode.hpp"; OPT="-O2";;
  mssse3_flags)   HEADER_KIND="base"; MAIN_HEADER="$ROOT/research/qoi-next/isa-opt/qn_lean_base_decode.hpp"; OPT="-O2 -mssse3";;
  mavx2_flags)    HEADER_KIND="base"; MAIN_HEADER="$ROOT/research/qoi-next/isa-opt/qn_lean_base_decode.hpp"; OPT="-O2 -mavx2";;
  opt_sse2)       HEADER_KIND="isa"; OPT="-O2";;
  opt_ssse3)      HEADER_KIND="isa"; OPT="-O2 -mssse3";;
  opt_avx2)       HEADER_KIND="isa"; OPT="-O2 -mavx2";;
  opt_avx2_d1)    HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_DISPATCH=1);;
  opt_avx2_d2)    HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_DISPATCH=2);;
  opt_ssse3_d1)   HEADER_KIND="isa"; OPT="-O2 -mssse3"; EXTRA+=(-DQN_ISA_DISPATCH=1);;
  opt_avx2_nolut) HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_CONST_TABLES=0);;
  opt_avx2_nt)    HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_NT=1);;
  opt_avx2_nt_all) HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_NT=1 -DQN_ISA_NT_MIN_BYTES=0);;
  opt_avx2_d1_nt) HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_DISPATCH=1 -DQN_ISA_NT=1);;
  opt_avx2_d2_nt) HEADER_KIND="isa"; OPT="-O2 -mavx2"; EXTRA+=(-DQN_ISA_DISPATCH=2 -DQN_ISA_NT=1);;
  *) echo "unknown variant: $VARIANT" >&2; exit 2;;
esac
cp "$MAIN_HEADER" "$INC/qn_lean_decode.hpp"
COMMON_INC=(-I"$INC" -I"$ROOT/research/qoi-next/isa-opt" -I"$REF" -I"$ROOT/benchmark" -I"$ROOT/include")
WARN=(-Wall -Wextra -Wno-unused-parameter)
FLAGS=(-DQN_ISA_VARIANT="\"$VARIANT\"" -DQN_ISA_HEADER_KIND="\"$HEADER_KIND\"" -DQN_ISA_BUILD_FLAGS="\"$OPT -std=c++14 -DNDEBUG ${EXTRA[*]:-} (GCC)\"")
echo "[build] variant=$VARIANT header=$HEADER_KIND opt=$OPT extra=${EXTRA[*]:-} target=$TARGET"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG "${WARN[@]}" "${FLAGS[@]}" "${COMMON_INC[@]}" \
      "$ROOT/research/qoi-next/isa-opt/isa_codec_test.cpp" \
      "$ROOT/benchmark/bench_image.cpp" "$ROOT/benchmark/qoypp_bench_image.cpp" \
      -lm -o "$VDIR/isa_codec_test"
  echo "[build] ok: $VDIR/isa_codec_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG "${WARN[@]}" "${FLAGS[@]}" "${COMMON_INC[@]}" \
      "$ROOT/research/qoi-next/isa-opt/isa_bench.cpp" \
      "$ROOT/benchmark/qoypp_bench_image.cpp" \
      "$BUILD/base_decode_tu.o" -lm -o "$VDIR/isa_bench"
  echo "[build] ok: $VDIR/isa_bench"
fi
