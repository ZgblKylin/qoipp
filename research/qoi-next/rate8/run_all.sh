#!/usr/bin/env bash
# Reproduce the round-7 W8/GW8 codec validation on WSL (CPU1 by default).
# Writes only research/qoi-next/rate8/results/ and
# bin/qoi-next-research/build-rate8/ (raw data and streams stay in ignored bin/).
# Inputs: review-rate6/sizes.csv (authoritative estimates), round6 raw files,
# realset/results/all_streams.csv (geometry), screen.json (ref provenance).
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QN_RATE8_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rate8}"
RES="$ROOT/research/qoi-next/rate8/results"
RAW="$ROOT/bin/qoi-next-research/data/round6/raw"
REVIEW="$ROOT/bin/qoi-next-research/review-rate6"
ALL="$ROOT/research/qoi-next/realset/results/all_streams.csv"
CPU="${QN_RATE8_CPU:-1}"
cd "$ROOT"
mkdir -p "$RES"
if [ "${QN_RATE8_SKIP_BUILD:-0}" != "1" ]; then
  bash "$SCRIPT_DIR/build.sh" -O2
  {
    echo "date_utc: $(date -u +%Y-%m-%dT%H:%M:%SZ)"
    echo "uname: $(uname -a)"
    echo "gcc: $(g++ --version | head -1)"
    echo "cpu: $(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
    echo "nproc: $(nproc)"
    echo "flags: -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter (scalar reference)"
  } > "$RES/ENV.txt"
fi
if [ "${QN_RATE8_SKIP_TEST:-0}" != "1" ]; then
  echo "[run] rate8_test (CPU$CPU)"
  taskset -c "$CPU" "$BUILD/rate8_test" --out "$RES/test_summary.json" | tee "$RES/test.log"
fi
if [ "${QN_RATE8_SKIP_MEASURE:-0}" != "1" ]; then
  echo "[run] measure 196 x W8/GW8 (CPU$CPU), loadavg $(cat /proc/loadavg)"
  taskset -c "$CPU" "$BUILD/rate8_measure" --sizes "$REVIEW/sizes.csv" --streams "$ALL" --raw-dir "$RAW" --out "$RES/streams.csv" --streams-dir "$BUILD/streams" > "$RES/measure.log" 2>&1
  tail -2 "$RES/measure.log"
fi
echo "[run] summarize"
python3 "$SCRIPT_DIR/summarize.py" --streams-dir "$BUILD/streams" > "$RES/summary_tables.stdout"
tail -20 "$RES/summary_tables.stdout"
if [ "${QN_RATE8_SKIP_BENCH:-0}" != "1" ] && [ -x "$BUILD/rate8_bench" ]; then
  echo "[run] simple scalar throughput baseline (CPU$CPU; not a gate)"
  taskset -c "$CPU" "$BUILD/rate8_bench" --streams "$RES/streams.csv" --raw-dir "$RAW" --out "$RES/bench.json" > "$RES/bench.csv"
  cat "$RES/bench.csv"
fi
echo "[done] results: $RES ; binaries/streams: $BUILD"
