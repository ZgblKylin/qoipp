#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
OUT=research/qoi-next/exp17_grammar/results/ablation
MANIFESTS='bear_i420 bear_rgba bear_yuva i420_full320 i420_strat new4_i420 new4_rgba new4_yuva rgb_full59 rgb_strat rgba_full148 rgba_strat yuva_full119 yuva_strat'
mkdir -p "$OUT"
for v in v2_B v2_C v2_A_b2r_open v2_B_b2r_open; do
  mkdir -p "$OUT/$v"
  (
    for m in $MANIFESTS; do
      BENCH_SKIP_UPSTREAM=1 "$B/bench_$v" "research/qoi-next/perf14/manifests/$m.tsv" "$OUT/$v/$m.tsv"
    done
    echo DONE > "$OUT/$v/.done"
  ) > "$OUT/$v.log" 2>&1 &
done
wait
echo ABLATION_DONE