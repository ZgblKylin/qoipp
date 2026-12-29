#!/usr/bin/env bash
# Build the round-3 bench-rounds plugins (lean-tiers, shared-tag).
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

# lean-tiers primary: policy=POLICY_2_4_5, decode unpack=UNPACK_SCALAR (default).
"$CXX" "${COMMON[@]}" -I"$ROOT/research/qoi-next/lean-tiers" \
  -o "$OUT/r03_lean.so" "$SCRIPT_DIR/adapter_lean_tiers.cpp"
# lean-tiers supplemental: same source, decode unpack=UNPACK_SIMD.
"$CXX" "${COMMON[@]}" -DQNB_LEAN_UNPACK=1 -I"$ROOT/research/qoi-next/lean-tiers" \
  -o "$OUT/r03_lean_simd.so" "$SCRIPT_DIR/adapter_lean_tiers.cpp"
# shared-tag: mode=MODE_SHARED, slice_rows=0, decode unpack=UNPACK_SCALAR.
"$CXX" "${COMMON[@]}" -I"$ROOT/research/qoi-next/shared-tag" \
  -o "$OUT/r03_shared.so" "$SCRIPT_DIR/adapter_shared_tag.cpp"
# shared-tag supplemental: same source, decode unpack=UNPACK_SIMD.
"$CXX" "${COMMON[@]}" -DQNB_SHARED_UNPACK=1 -I"$ROOT/research/qoi-next/shared-tag" \
  -o "$OUT/r03_shared_simd.so" "$SCRIPT_DIR/adapter_shared_tag.cpp"
echo "[round03] built into $OUT"
