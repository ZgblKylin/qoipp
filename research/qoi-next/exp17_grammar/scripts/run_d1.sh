#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
OUT=research/qoi-next/exp17_grammar/results/ablation/v2_D1
mkdir -p "$OUT"
for m in bear_i420 bear_rgba bear_yuva i420_full320 i420_strat new4_i420 new4_rgba new4_yuva rgb_full59 rgb_strat rgba_full148 rgba_strat yuva_full119 yuva_strat; do
  BENCH_SKIP_UPSTREAM=1 "$B/bench_v2_D1" "research/qoi-next/perf14/manifests/$m.tsv" "$OUT/$m.tsv"
done
echo D1_DONE