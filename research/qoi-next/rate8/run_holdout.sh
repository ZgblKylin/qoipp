#!/usr/bin/env bash
# Reproduce the round-7 W8/GW8 independent-holdout (task-36) actual measurement:
# 130 held-out streams (57 items; photo 48, game 48, window 2, screen 32).
# Writes research/qoi-next/rate8/results/holdout_* and
# bin/qoi-next-research/build-rate8/holdout_streams/ (ignored bin/).
# The 196-stream main set is NOT rerun here (use run_all.sh for that).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_RATE8_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rate8}"
RES="$ROOT/research/qoi-next/rate8/results"
INDEX="$ROOT/bin/qoi-next-research/data/round7/streams.tsv"
EST="$ROOT/research/qoi-next/rate8-holdout/results/est_w8_gw8.csv"
CPU="${QN_RATE8_CPU:-1}"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QN_RATE8_SKIP_BUILD:-0}" != "1" ]; then
  g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "$SCRIPT_DIR/rate8_holdout_measure.cpp" -o "$BUILD/rate8_holdout_measure"
  echo "[build] ok: $BUILD/rate8_holdout_measure"
fi
echo "[run] holdout 130 x W8/GW8 (CPU$CPU), loadavg $(cat /proc/loadavg)"
taskset -c "$CPU" "$BUILD/rate8_holdout_measure" --index "$INDEX" --est "$EST" --out "$RES/holdout_actual.csv" --streams-dir "$BUILD/holdout_streams" > "$RES/holdout_measure.log" 2>&1
tail -4 "$RES/holdout_measure.log"
echo "[run] summarize_holdout (raw/stream sha256 + est_summary reconciliation)"
python3 "$SCRIPT_DIR/summarize_holdout.py" > "$RES/holdout_summary.stdout"
grep -E "(w8_actual_equals_est|gw8_actual_equals_est|w8_roundtrip_exact|gw8_roundtrip_exact|est_summary_all_match|raw_sha256_verified|stream_files_hashed)" "$RES/holdout_summary.stdout"
echo "[done] results: $RES/holdout_actual.csv, holdout_summary.json, holdout_tables.md, holdout_stream_sha256.csv"
