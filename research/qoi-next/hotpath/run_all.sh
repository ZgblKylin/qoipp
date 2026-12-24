#!/usr/bin/env bash
# Rebuild and reproduce the QOI Next hot-path results (WSL x86-64, CPU2).
# Usage: bash research/qoi-next/hotpath/run_all.sh [runs]
#   runs: number of full 25-sample benchmark passes (default 2: main + repeat).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-hotpath"
RES="$SCRIPT_DIR/results"
RUNS="${1:-2}"
mkdir -p "$RES"
bash "$SCRIPT_DIR/build.sh"
"$BUILD/hotpath_test" | tee "$RES/hotpath_test.log"
i=0
while [ "$i" -lt "$RUNS" ]; do
    if [ "$i" -eq 0 ]; then name=hotpath_bench_o2_sse2; else name=hotpath_bench_o2_sse2_repeat$i; fi
    echo "[run] $name (CPU2, 25 samples, no encode timing, loadavg $(cut -d' ' -f1-3 /proc/loadavg))"
    taskset -c 2 "$BUILD/hotpath_bench" --cpu 2 --samples 25 --warmup 3 --no-encode \
        --out "$RES/$name.json" > "$RES/$name.log" 2>&1
    i=$((i + 1))
done
python3 "$SCRIPT_DIR/make_tables.py"
echo "[done] results in $RES"
