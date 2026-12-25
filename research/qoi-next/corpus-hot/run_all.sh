#!/usr/bin/env bash
# QOI Next round-5 corpus-hot: lean-hot {2,4}/{2,4,5} over the 37-item corpus (22 opaque items).
# Run from WSL: bash research/qoi-next/corpus-hot/run_all.sh
# Writes only research/qoi-next/corpus-hot/results/ and bin/qoi-next-research/build-corpus-hot/.
# data/round3 is read-only. Pinned CPU defaults to 1 (override with CORPUS_HOT_CPU).
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$root/bin/qoi-next-research/build-corpus-hot"
results="$here/results"
cpu="${CORPUS_HOT_CPU:-1}"
mkdir -p "$build" "$results"
cd "$root"
if [ ! -f "$data/manifest.json" ] || [ ! -f "$data/dataset.tsv" ]; then
  echo "missing rebuilt corpus under $data" >&2
  exit 2
fi
{
  echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
  echo "kernel: $(uname -srmo)"
  echo "g++: $(g++ --version | head -1)"
  echo "gcc: $(gcc --version | head -1)"
  echo "python: $(python3 --version 2>&1)"
  echo "cpu_model: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ *//')"
  echo "nproc: $(nproc)"
  echo "pinned_cpu_requested: $cpu"
  echo "loadavg_at_start: $(cat /proc/loadavg)"
  echo "vendor_sha256 (lean-hot):"
  (cd "$here/vendor" && sha256sum qn_lean_decode.hpp qn_lean_encode.hpp)
} > "$build/meta.txt"
cat "$build/meta.txt"
python3 -B "$here/verify_corpus.py" --data "$data" --out "$results/corpus_rebuild_check.json" | tee "$build/verify_corpus.log"
python3 -B "$here/prepare_items.py" --inventory "$root/research/qoi-next/corpus/results/inventory.csv" --out "$build/items.tsv" | tee "$build/prepare_items.log"
bash "$here/build.sh"
# One pass of full correctness / capacity / tails / header / model-side checks (132 streams).
taskset -c "$cpu" "$build/corpus_hot_bench" --mode check --data "$data" --items "$build/items.tsv" \
  --out "$results/verification.json" --cpu "$cpu" | tee "$build/verify.log"
# 3 benchmark rounds, CPU1, 25 samples, 3 warmups; 12 ops/item (hot + cold reference); perf counters per sample.
for R in 1 2 3; do
  taskset -c "$cpu" "$build/corpus_hot_bench" --mode bench --round "$R" --samples 25 --warmup 3 --cpu "$cpu" \
    --data "$data" --items "$build/items.tsv" --out "$results/bench_round${R}.json" \
    | tee "$build/bench_round${R}.log"
done
python3 -B "$here/summarize_hot.py" | tee "$build/summarize.log"
echo "[run_all] done"
