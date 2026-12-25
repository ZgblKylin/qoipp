#!/usr/bin/env bash
# Re-run the 3 formal corpus-hot benchmark rounds (CPU1, 25 samples, 3 warmups) using the existing build.
# Writes results/bench_round{1,2,3}.json and build-corpus-hot/bench_round{1,2,3}.log.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$root/bin/qoi-next-research/build-corpus-hot"
results="$here/results"
cpu="${CORPUS_HOT_CPU:-1}"
cd "$root"
if [ ! -x "$build/corpus_hot_bench" ]; then echo "missing $build/corpus_hot_bench; run build.sh first" >&2; exit 2; fi
for R in 1 2 3; do
  echo "[bench] round $R start $(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)"
  taskset -c "$cpu" "$build/corpus_hot_bench" --mode bench --round "$R" --samples 25 --warmup 3 --cpu "$cpu" \
    --data "$data" --items "$build/items.tsv" --out "$results/bench_round${R}.json" \
    | tee "$build/bench_round${R}.log"
  echo "[bench] round $R done $(date -u +%Y-%m-%dT%H:%M:%SZ) loadavg=$(cat /proc/loadavg)"
done
