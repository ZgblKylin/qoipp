#!/usr/bin/env bash
# Rebuild and reproduce the QOI Next fast-path results (WSL x86-64, CPU1).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-fastpath"
RES="$SCRIPT_DIR/results"
mkdir -p "$RES"
bash "$SCRIPT_DIR/build.sh"
"$BUILD/fastpath_test" | tee "$RES/fastpath_test.log"
echo "[run] main 25-sample benchmark (default -O2, SSE2 baseline)"
taskset -c 1 "$BUILD/fastpath_bench" --cpu 1 --samples 25 --warmup 3 \
    --out "$RES/bench_o2_sse2.json" > "$RES/bench_o2_sse2.log" 2>&1
echo "[run] repeat photo-only benchmark"
taskset -c 1 "$BUILD/fastpath_bench" --cpu 1 --samples 25 --warmup 3 \
    --scenarios photo/rgb24,photo/i420,photo/nv12 \
    --out "$RES/bench_o2_sse2_photo_repeat.json" > "$RES/bench_o2_sse2_photo_repeat.log" 2>&1
for v in ssse3 avx2; do
    echo "[run] build + photo-only benchmark with -m$v"
    QNF_BUILD_DIR="$BUILD/$v" bash "$SCRIPT_DIR/build.sh" "-O2 -m$v"
    "$BUILD/$v/fastpath_test" > /dev/null
    taskset -c 1 "$BUILD/$v/fastpath_bench" --cpu 1 --samples 25 --warmup 3 \
        --scenarios photo/rgb24,photo/i420,photo/nv12 \
        --out "$RES/bench_o2_${v}_photo.json" > "$RES/bench_o2_${v}_photo.log" 2>&1
done
python3 "$SCRIPT_DIR/make_tables.py"
echo "[done] results in $RES"