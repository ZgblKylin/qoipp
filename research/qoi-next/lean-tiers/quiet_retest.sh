#!/usr/bin/env bash
# Quiet-window retest of the two photo scenarios for all five policies.
# Run only when the machine is idle (check: cat /proc/loadavg).
#   CPU2, 25 samples x 3 rounds, same binary and buffers as the formal run.
# Outputs: results/bench_quiet{1,2,3}.json, results/SUMMARY_quiet.md,
#          results/summary_quiet.json, results/bench_all_quiet.csv.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-lean-tiers"
RES="$ROOT/research/qoi-next/lean-tiers/results"
cd "$ROOT"
if [ ! -x "$BUILD/lean_bench" ]; then
  bash "$SCRIPT_DIR/build.sh" -O2 bench
fi
echo "[quiet] loadavg before: $(cat /proc/loadavg)"
for R in 1 2 3; do
  echo "[quiet] round $R loadavg $(cat /proc/loadavg)"
  taskset -c 2 "$BUILD/lean_bench" --cpu 2 --round "$R" --samples 25 --warmup 3 \
    --scenarios photo/nv12,photo/i420 --out "$RES/bench_quiet${R}.json"
done
QNL_SUMMARY_TAG=quiet QNL_ROUND_GLOB="bench_quiet*.json" python3 "$SCRIPT_DIR/summarize.py"
echo "[quiet] loadavg after: $(cat /proc/loadavg)"