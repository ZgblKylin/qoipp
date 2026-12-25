#!/usr/bin/env bash
# QOI Next round-4 corpus bench: rebuild is done on Windows first
#   python -B research/qoi-next/corpus/build_corpus.py
# This script (WSL/Linux) verifies the rebuilt corpus, compiles the batch tool from the
# vendored lean-tiers headers, runs the full opaque verification, 3 x 25-sample benchmark
# rounds on CPU3, one alpha-flattened diagnostic round, and regenerates the summary.
# Usage: bash research/qoi-next/corpus-bench/run_all.sh            (full run)
#        bash research/qoi-next/corpus-bench/run_all.sh --alpha-only  (rebuild + alpha diag + summary only)
# Writes only research/qoi-next/corpus-bench/results/ and bin/qoi-next-research/build-corpus-bench/.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
data="$root/bin/qoi-next-research/data/round3"
build="$root/bin/qoi-next-research/build-corpus-bench"
results="$here/results"
alpha_only=0
if [ "${1:-}" = "--alpha-only" ]; then alpha_only=1; fi
mkdir -p "$build" "$results"
cd "$root"

if [ ! -f "$data/manifest.json" ] || [ ! -f "$data/dataset.tsv" ]; then
  echo "missing rebuilt corpus under $data; run on Windows: python -B research/qoi-next/corpus/build_corpus.py" >&2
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
  echo "loadavg_at_start: $(cat /proc/loadavg)"
  echo "vendor_sha256:"
  (cd "$here/vendor" && sha256sum qn_lean_decode.hpp qn_lean_encode.hpp)
} > "$build/meta.txt"
cat "$build/meta.txt"

python3 -B "$here/verify_corpus.py" --data "$data" --out "$results/corpus_rebuild_check.json" | tee "$build/verify_corpus.log"
python3 -B "$here/prepare_items.py" --inventory "$root/research/qoi-next/corpus/results/inventory.csv" --out "$build/items.tsv" | tee "$build/prepare_items.log"

g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -I "$here/vendor" \
  -DQNL_BUILD_FLAGS='"-O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter; SSE2 baseline; QNL_SIMD_LAYOUT=2 default"' \
  "$here/corpus_bench.cpp" -o "$build/corpus_bench" 2>&1 | tee "$build/compile.log"
echo "build: $build/corpus_bench ($(sha256sum "$build/corpus_bench" | cut -d' ' -f1))" | tee -a "$build/compile.log"

if [ "$alpha_only" -eq 0 ]; then
  # One pass of full correctness checks (capacity/tails/header/tag/roundtrip/error paths).
  taskset -c 3 "$build/corpus_bench" --mode check --data "$data" --items "$build/items.tsv" \
    --out "$results/verification.json" --cpu 3 | tee "$build/verify.log"

  # 3 benchmark rounds, CPU3, 25 samples each, 3 warmups, op order rotated per sample.
  for R in 1 2 3; do
    taskset -c 3 "$build/corpus_bench" --mode bench --round "$R" --samples 25 --warmup 3 --cpu 3 \
      --data "$data" --items "$build/items.tsv" --out "$results/bench_round${R}.json" \
      | tee "$build/bench_round${R}.log"
  done
fi

# Alpha items: the lean codec cannot carry alpha.  This single diagnostic round measures only
# the already-flattened RGB24/I420/NV12 raw files of the 15 alpha items (--alpha-only skips
# opaque items) and is labelled diagnostic_flattened_alpha everywhere.
taskset -c 3 "$build/corpus_bench" --mode bench --round 1 --samples 25 --warmup 3 --cpu 3 \
  --alpha-only --data "$data" --items "$build/items.tsv" \
  --out "$results/bench_alpha_diag_round1.json" | tee "$build/bench_alpha_diag.log"

python3 -B "$here/summarize_bench.py" | tee "$build/summarize.log"

echo "[run_all] done"
