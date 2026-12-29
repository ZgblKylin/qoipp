#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
OUT=research/qoi-next/exp17_grammar/results/bench_san
mkdir -p "$OUT"
gcc -O1 -g -std=gnu99 -fsanitize=address,undefined -fno-omit-frame-pointer -Ithird_party -Iresearch/qoi-next/exp17_grammar -DBENCH_HEADER='"qoi_next_v2.h"' research/qoi-next/exp17_grammar/tests/bench_v2.c -o "$B/bench_v2_san"
for m in new4_i420 new4_rgba new4_yuva bear_i420 bear_rgba bear_yuva i420_strat rgb_strat rgba_strat yuva_strat; do
  echo "[san bench] $m"
  BENCH_SKIP_UPSTREAM=1 ASAN_OPTIONS=detect_leaks=1 UBSAN_OPTIONS=print_stacktrace=1 "$B/bench_v2_san" "research/qoi-next/perf14/manifests/$m.tsv" "$OUT/$m.v2.tsv"
done
echo SAN_BENCH_DONE