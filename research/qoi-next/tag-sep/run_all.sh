#!/usr/bin/env bash
# Reproduce E10 tag-separation results (WSL x86-64, CPU4, 25 samples/round).
# Usage: bash research/qoi-next/tag-sep/run_all.sh [main_rounds]
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-tag-sep"
RES="$SCRIPT_DIR/results"
RUNS="${1:-3}"
mkdir -p "$RES"
cd "$ROOT"
bash "$SCRIPT_DIR/build.sh"
taskset -c 4 "$BUILD/tagsep_test" | tee "$RES/tagsep_test.log"
i=1
while [ "$i" -le "$RUNS" ]; do
    name="bench_photo_nv12_round$i"
    echo "[run] $name (CPU4, 25 samples, loadavg $(cut -d' ' -f1-3 /proc/loadavg))"
    taskset -c 4 "$BUILD/tagsep_bench" --cpu 4 --samples 25 --warmup 3 \
        --scenarios "photo/nv12" --out "$RES/$name.json" > "$RES/$name.log" 2>&1
    i=$((i + 1))
done
echo "[run] bench_photo_i420_round1 (supplementary, 25 samples)"
taskset -c 4 "$BUILD/tagsep_bench" --cpu 4 --samples 25 --warmup 3 \
    --scenarios "photo/i420" --out "$RES/bench_photo_i420_round1.json" > "$RES/bench_photo_i420_round1.log" 2>&1
echo "[run] bench_real_nv12_round1 (supplementary, 25 samples, no encode timing)"
taskset -c 4 "$BUILD/tagsep_bench" --cpu 4 --samples 25 --warmup 3 --no-encode \
    --scenarios "real/win_img28/nv12,real/win_img0/nv12" --out "$RES/bench_real_nv12_round1.json" > "$RES/bench_real_nv12_round1.log" 2>&1
python3 "$SCRIPT_DIR/summarize.py"
echo "[done] results in $RES"
