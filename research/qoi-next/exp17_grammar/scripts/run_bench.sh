#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
OUT=research/qoi-next/exp17_grammar/results/bench
mkdir -p "$OUT"
MANIFESTS='bear_i420 bear_rgba bear_yuva i420_full320 i420_strat new4_i420 new4_rgba new4_yuva rgb_full59 rgb_strat rgba_full148 rgba_strat yuva_full119 yuva_strat'
for m in $MANIFESTS; do
  echo "[bench] $m"
  "$B/bench_v2" "research/qoi-next/perf14/manifests/$m.tsv" "$OUT/$m.v2.tsv"
  "$B/bench_ref16" "research/qoi-next/perf14/manifests/$m.tsv" "$OUT/$m.ref16.tsv"
done
echo BENCH_DONE