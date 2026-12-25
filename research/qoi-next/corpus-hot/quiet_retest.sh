#!/usr/bin/env bash
# Optional low-load supplementary retest of the same corpus-hot workload (CPU1, 25 samples x 3 rounds).
# Writes results/quiet_round{1,2,3}.json and re-summarizes; quiet_* files are labeled supplementary, not exclusive-quiet.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$root/bin/qoi-next-research/build-corpus-hot"
results="$here/results"
cpu="${CORPUS_HOT_CPU:-1}"
cd "$root"
if [ ! -x "$build/corpus_hot_bench" ]; then echo "missing $build/corpus_hot_bench; run run_all.sh first" >&2; exit 2; fi
for R in 1 2 3; do
  taskset -c "$cpu" "$build/corpus_hot_bench" --mode bench --round "$R" --samples 25 --warmup 3 --cpu "$cpu" \
    --data "$data" --items "$build/items.tsv" --out "$results/quiet_round${R}.json" \
    | tee "$build/quiet_round${R}.log"
done
python3 -B "$here/summarize_hot.py" | tee "$build/summarize_quiet.log"
echo "[quiet_retest] done"
