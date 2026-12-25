#!/usr/bin/env bash
# Build corpus-hot bench: lean-hot primary + generated cold lean-tiers reference (namespace qnlean_cold).
# Usage: bash research/qoi-next/corpus-hot/build.sh
# Writes only to bin/qoi-next-research/build-corpus-hot/; reads vendor/ and lean-tiers/ read-only.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="${QNH_BUILD_DIR:-$root/bin/qoi-next-research/build-corpus-hot}"
ref="$build/ref"
vendor="$here/vendor"
tiers="$root/research/qoi-next/lean-tiers"
mkdir -p "$build" "$ref"
# Generate the untouched lean-tiers headers under namespace qnlean_cold into the build dir.
sed -e 's/QN_LEAN_DECODE_HPP/QN_LEAN_COLD_DECODE_HPP/g' -e 's/\bqnlean\b/qnlean_cold/g' \
    "$tiers/qn_lean_decode.hpp" > "$ref/qn_lean_cold_decode.hpp"
sed -e 's/QN_LEAN_ENCODE_HPP/QN_LEAN_COLD_ENCODE_HPP/g' -e 's/\bqnlean\b/qnlean_cold/g' \
    -e 's|#include "qn_lean_decode.hpp"|#include "qn_lean_cold_decode.hpp"|' \
    "$tiers/qn_lean_encode.hpp" > "$ref/qn_lean_cold_encode.hpp"
g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I "$vendor" -I "$ref" \
  -DQNL_BUILD_FLAGS='"-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter; SSE2 baseline; QNL_SIMD_LAYOUT=2 default; lean-hot hot decoder + cold lean-tiers reference"' \
  "$here/corpus_hot_bench.cpp" -o "$build/corpus_hot_bench" 2>&1 | tee "$build/compile.log"
echo "build: $build/corpus_hot_bench ($(sha256sum "$build/corpus_hot_bench" | cut -d' ' -f1))" | tee -a "$build/compile.log"
echo "vendor (lean-hot):" | tee -a "$build/compile.log"
sha256sum "$vendor/qn_lean_decode.hpp" "$vendor/qn_lean_encode.hpp" | tee -a "$build/compile.log"
echo "ref (cold lean-tiers, generated):" | tee -a "$build/compile.log"
sha256sum "$ref/qn_lean_cold_decode.hpp" "$ref/qn_lean_cold_encode.hpp" | tee -a "$build/compile.log"
