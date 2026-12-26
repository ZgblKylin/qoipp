#!/usr/bin/env bash
# Reproduction script. Self-tests, alpha mapping probe and workspace measurements
# are quick. Set RUN_REAL=0 to skip the 177-stream real round8 holdout trials
# (they take several minutes per mode because the streaming prototype reparses
# a unit on every refill; see REPORT.md limitations).
set -euo pipefail
cd "$(dirname "$0")/../../.."
OUT=bin/qoi-next-research/build-container9
RES=research/qoi-next/container9/results
bash research/qoi-next/container9/build.sh
mkdir -p "$RES"
taskset -c 2 "$OUT/qnc_selftest" "$RES" | tee "$RES/selftest.log"
taskset -c 2 "$OUT/qnc_alpha9_probe" | tee "$RES/alpha9_probe.log"
taskset -c 2 "$OUT/qnc_workspace" "$RES/workspace_measurements.csv" | tee "$RES/workspace.log"
if [[ "${RUN_REAL:-1}" == "1" ]]; then
  CHUNK_IDS="r8screen03,r8win01,r8screen06,r8screen08,r8screen04,r8win00,r8photo04"
  taskset -c 2 "$OUT/qnc_real" bin/qoi-next-research/data/round8/streams.tsv "$RES/qnc_real_rgb8.csv" rgb8 "$CHUNK_IDS"
  taskset -c 3 "$OUT/qnc_real" bin/qoi-next-research/data/round8/streams.tsv "$RES/qnc_real_yuv8.csv" yuv8 "$CHUNK_IDS"
  taskset -c 4 "$OUT/qnc_real" bin/qoi-next-research/data/round8/streams.tsv "$RES/qnc_real_yuv9.csv" yuv9 "$CHUNK_IDS" 7
fi
python3 research/qoi-next/container9/summarize.py > "$RES/summary_stdout.txt"
echo "done: $RES/summary.json"
