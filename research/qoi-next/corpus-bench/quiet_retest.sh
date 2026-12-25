#!/usr/bin/env bash
# Optional low-load supplementary retest of the same opaque corpus workload (CPU3, 25 samples x 3 rounds).
# Run when the host is mostly idle and record /proc/loadavg per round; writes results/quiet_round{1,2,3}.json and then re-summarizes.
# The file/result prefix stays quiet_* for continuity; REPORT.md labels it as low-load supplementary (not exclusive quiet).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$root/bin/qoi-next-research/build-corpus-bench"
results="$here/results"
cd "$root"
if [ ! -x "$build/corpus_bench" ]; then echo "missing $build/corpus_bench; run run_all.sh first" >&2; exit 2; fi
for R in 1 2 3; do
  taskset -c 3 "$build/corpus_bench" --mode bench --round "$R" --samples 25 --warmup 3 --cpu 3 \
    --data "$data" --items "$build/items.tsv" --out "$results/quiet_round${R}.json" \
    | tee "$build/quiet_round${R}.log"
done
python3 -B "$here/summarize_bench.py" | tee "$build/summarize.log"
echo "[quiet_retest] done"
