#!/usr/bin/env bash
# Round-6 encoder-bench: build, verify, run three 25-sample rounds on CPU3, summarize.
# Usage: bash research/qoi-next/encoder-bench/run_all.sh
# Env overrides:
#   ENCODER_BENCH_SKIP_BUILD=1  reuse the built binary / existing meta
#   ENCODER_BENCH_CPU=3         pin CPU (default 3)
#   ENCODER_BENCH_SAMPLES=25 ENCODER_BENCH_WARMUP=3
# Writes only research/qoi-next/encoder-bench/results/ and
# bin/qoi-next-research/build-encoder-bench/. data/round3 is read-only.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
build="$root/bin/qoi-next-research/build-encoder-bench"
res="$here/results"
cpu="${ENCODER_BENCH_CPU:-3}"
samples="${ENCODER_BENCH_SAMPLES:-25}"
warmup="${ENCODER_BENCH_WARMUP:-3}"
mkdir -p "$build" "$res"
cd "$root"

if [ "${ENCODER_BENCH_SKIP_BUILD:-0}" != "1" ]; then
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
    echo "lz4_packages: $(dpkg -l | grep -i lz4 | awk '{print $2 "=" $3}' | tr '\n' ' ')"
    echo "lz4_header_version: $(grep -m1 '#define LZ4_VERSION_STRING' /usr/include/lz4.h | tr -s ' ')"
    echo "sources_sha256:"
    sha256sum "$here/encoder_bench.cpp" "$here/summarize.py" "$here/prepare_items.py" "$here/build.sh" "$here/run_all.sh" \
      "$root/research/qoi-next/dict-tiers/qn_dt_encode.hpp" "$root/research/qoi-next/dict-tiers/qn_dt_decode.hpp" \
      "$root/research/qoi-next/dict-tiers/qn_dt_hash.hpp" "$root/research/qoi-next/lean-hot/qn_lean_encode.hpp" \
      "$root/research/qoi-next/lean-hot/qn_lean_decode.hpp"
  } > "$res/ENV.txt"
  python3 -B "$here/prepare_items.py" | tee "$build/prepare_items.log"
  bash "$here/build.sh"
else
  python3 -B "$here/prepare_items.py" | tee "$build/prepare_items.log"
fi

echo "[run] check loadavg $(cat /proc/loadavg)"
taskset -c "$cpu" "$build/encoder_bench" --mode check --cpu "$cpu" --set all \
  --corpus-dir "$root/bin/qoi-next-research/data/round3" --real-dir "$root/bin/qoi-next-research/data/real" \
  --items "$build/items.tsv" --out "$res/verification.json" | tee "$build/check.log"

for R in 1 2 3; do
  echo "[run] round${R} loadavg $(cat /proc/loadavg)"
  taskset -c "$cpu" "$build/encoder_bench" --mode bench --round "$R" --cpu "$cpu" --set all \
    --samples "$samples" --warmup "$warmup" \
    --corpus-dir "$root/bin/qoi-next-research/data/round3" --real-dir "$root/bin/qoi-next-research/data/real" \
    --items "$build/items.tsv" --out "$res/round${R}.json" | tee "$build/round${R}.log"
done
python3 -B "$here/summarize.py" | tee "$build/summarize.log"
echo "[run_all] done"