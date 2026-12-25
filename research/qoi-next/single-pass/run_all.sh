#!/usr/bin/env bash
# Rebuild and reproduce the strict single-pass results (WSL x86-64, CPU3).
# Usage: bash research/qoi-next/single-pass/run_all.sh [runs]   (default runs=3)
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-single-pass"
RES="$SCRIPT_DIR/results"
RUNS="${1:-3}"
mkdir -p "$RES"
bash "$SCRIPT_DIR/build.sh"
{
  date -u '+%Y-%m-%dT%H:%M:%SZ'
  uname -a
  echo "nproc=$(nproc)"
  g++ --version | head -1
  lscpu | sed -n '1,18p'
  echo "loadavg_before_test=$(cat /proc/loadavg)"
} > "$RES/ENV.txt"
"$BUILD/single_pass_test" | tee "$RES/single_pass_test.log"
i=0
while [ "$i" -lt "$RUNS" ]; do
    if [ "$i" -eq 0 ]; then name=single_pass_bench_o2_sse2; else name=single_pass_bench_o2_sse2_repeat$i; fi
    echo "[run] $name (CPU3, 25 samples, loadavg $(cut -d' ' -f1-3 /proc/loadavg))" | tee -a "$RES/ENV.txt"
    taskset -c 3 "$BUILD/single_pass_bench" --cpu 3 --samples 25 --warmup 3 \
        --out "$RES/$name.json" > "$RES/$name.log" 2>&1
    echo "[done] $name (loadavg $(cut -d' ' -f1-3 /proc/loadavg))" | tee -a "$RES/ENV.txt"
    i=$((i + 1))
done
python3 "$SCRIPT_DIR/make_tables.py" | tee -a "$RES/ENV.txt"
echo "[done] results in $RES"
