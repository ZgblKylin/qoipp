#!/usr/bin/env bash
# Build the round-4 bench-rounds plugins (lean-hot, shared-hybrid, dict-opt).
# Usage: bash build.sh [output-plugin-dir]
# g++ -O2 -std=c++14 (SSE2 x86-64 baseline), no -march=native, no extra ISA flags.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../../.." && pwd)"
OUT="${1:-$ROOT/bin/qoi-next-research/build-bench-rounds/groups/g2/plugins}"
TPL="$ROOT/research/qoi-next/bench-rounds/template"
CXX="${CXX:-g++}"
mkdir -p "$OUT"
COMMON=(-O2 -std=c++14 -fPIC -shared -Wall -Wextra -Wno-unused-parameter -I"$TPL")

# lean-hot primary: policy=POLICY_2_4_5, decode unpack=UNPACK_SCALAR (default).
"$CXX" "${COMMON[@]}" -I"$ROOT/research/qoi-next/lean-hot" \
  -o "$OUT/r04_leanhot.so" "$SCRIPT_DIR/adapter_lean_hot.cpp"
# lean-hot supplemental: same source, decode unpack=UNPACK_SIMD (hot loop).
"$CXX" "${COMMON[@]}" -DQNB_LEAN_UNPACK=1 -I"$ROOT/research/qoi-next/lean-hot" \
  -o "$OUT/r04_leanhot_simd.so" "$SCRIPT_DIR/adapter_lean_hot.cpp"
# shared-hybrid: mode=MODE_SHARED245, slice_rows=0, decode unpack=UNPACK_SCALAR.
"$CXX" "${COMMON[@]}" -I"$ROOT/research/qoi-next/shared-hybrid" \
  -o "$OUT/r04_hybrid.so" "$SCRIPT_DIR/adapter_shared_hybrid.cpp"
# shared-hybrid supplemental: same source, decode unpack=UNPACK_SIMD.
"$CXX" "${COMMON[@]}" -DQNB_HYBRID_UNPACK=1 -I"$ROOT/research/qoi-next/shared-hybrid" \
  -o "$OUT/r04_hybrid_simd.so" "$SCRIPT_DIR/adapter_shared_hybrid.cpp"
# dict-opt: dict=DICT_DIRECT_FAST, fifo_lookup=FIFO_LINEAR, simd=true, unpack=SCALAR.
"$CXX" "${COMMON[@]}" -I"$ROOT/research/qoi-next/dict-opt" \
  -o "$OUT/r04_dict.so" "$SCRIPT_DIR/adapter_dict_opt.cpp"
# dict-opt supplemental: dict=DICT_NONE.
"$CXX" "${COMMON[@]}" -DQNB_DICT_NONE=1 -I"$ROOT/research/qoi-next/dict-opt" \
  -o "$OUT/r04_dict_none.so" "$SCRIPT_DIR/adapter_dict_opt.cpp"
echo "[round04] built into $OUT"
