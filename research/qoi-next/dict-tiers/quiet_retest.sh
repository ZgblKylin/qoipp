#!/usr/bin/env bash
# Second-set 25-sample x 3-round run when the machine is quieter (CPU4).
# Writes results/dict_tiers_bench_quiet{1,2,3}.json and results/ENV_quiet.txt.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="$ROOT/bin/qoi-next-research/build-dict-tiers"
RES="$SCRIPT_DIR/results"
RUNS="${1:-3}"
mkdir -p "$RES"
echo "quiet_retest_start=$(date -u '+%Y-%m-%dT%H:%M:%SZ') loadavg=$(cat /proc/loadavg)" > "$RES/ENV_quiet.txt"
i=0
while [ "$i" -lt "$RUNS" ]; do
  r=$((i + 1))
  echo "quiet$r utc=$(date -u '+%Y-%m-%dT%H:%M:%SZ') loadavg_before=$(cat /proc/loadavg)" | tee -a "$RES/ENV_quiet.txt"
  taskset -c 4 "$BUILD/dict_tiers_bench" --cpu 4 --samples 25 --warmup 3 \
      --out "$RES/dict_tiers_bench_quiet$r.json" > "$RES/dict_tiers_bench_quiet$r.log" 2>&1
  echo "quiet$r loadavg_after=$(cat /proc/loadavg)" | tee -a "$RES/ENV_quiet.txt"
  i=$((i + 1))
done
echo "quiet_retest_done=$(date -u '+%Y-%m-%dT%H:%M:%SZ') loadavg=$(cat /proc/loadavg)" | tee -a "$RES/ENV_quiet.txt"
