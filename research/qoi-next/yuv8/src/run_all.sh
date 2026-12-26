#!/usr/bin/env bash
# Reproduce the YUV8 research build, tests, benchmark and manifests.
# Run from WSL/Linux; writes only under research/qoi-next/yuv8/results and ignored bin/.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
cd "$ROOT"

B="bin/qoi-next-research/build-yuv8"
R="research/qoi-next"
OUT="$R/yuv8/results"
CPU="${YUV8_CPU:-2}"
REPS="${YUV8_BENCH_REPS:-2}"
mkdir -p "$B/results" "$B/streams/main" "$B/streams/round8" "$OUT"

g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow \
  -o "$B/yuv8_tool" "$R/yuv8/src/yuv8_tool.cpp" \
  | tee "$B/results/compile.log"

{
echo "date=$(date -Is)"
echo "uname=$(uname -a)"
echo "g++=$(g++ --version | head -1)"
echo "cpu=$(grep -m1 'model name' /proc/cpuinfo | sed 's/^[^:]*: *//')"
echo "cpu_pin=$CPU"
echo "build=-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow (scalar, no SIMD flags)"
echo "bench_reps=$REPS"
} > "$OUT/ENV.txt"

taskset -c "$CPU" "$B/yuv8_tool" boundary \
  --out-csv "$B/results/boundary.csv" \
  --summary-csv "$B/results/boundary_summary.csv" \
  > "$B/results/boundary.stdout" 2> "$B/results/boundary.stderr"

taskset -c "$CPU" "$B/yuv8_tool" verify \
  --i420 bin/qoi-next-research/review-rate7/i420.csv \
  --streams "$R/rate8/results/streams.csv" \
  --holdout "$R/rate8/results/holdout_actual.csv" \
  --raw-root bin/qoi-next-research/data/round6/raw \
  --raw-root bin/qoi-next-research/data/round7/raw \
  --out-csv "$B/results/verify.csv" \
  --mode-csv "$B/results/mode_stats.csv" \
  --trace-csv "$B/results/trace.csv" \
  --trace-item win07 \
  --trace-events "$B/results/trace_events_win07.csv" \
  > "$B/results/verify.stdout" 2> "$B/results/verify.stderr"

taskset -c "$CPU" "$B/yuv8_tool" errors \
  --i420 bin/qoi-next-research/review-rate7/i420.csv \
  --streams "$R/rate8/results/streams.csv" \
  --holdout "$R/rate8/results/holdout_actual.csv" \
  --raw-root bin/qoi-next-research/data/round6/raw \
  --raw-root bin/qoi-next-research/data/round7/raw \
  --out-csv "$B/results/errors.csv" \
  --summary-csv "$B/results/errors_summary.csv" \
  --actual-csv "$B/results/errors_actual.csv" \
  > "$B/results/errors.stdout" 2> "$B/results/errors.stderr"

taskset -c "$CPU" "$B/yuv8_tool" bench \
  --i420 bin/qoi-next-research/review-rate7/i420.csv \
  --streams "$R/rate8/results/streams.csv" \
  --holdout "$R/rate8/results/holdout_actual.csv" \
  --raw-root bin/qoi-next-research/data/round6/raw \
  --raw-root bin/qoi-next-research/data/round7/raw \
  --reps "$REPS" \
  --out-csv "$B/results/bench.csv" \
  > "$B/results/bench.stdout" 2> "$B/results/bench.stderr"

taskset -c "$CPU" "$B/yuv8_tool" round8 \
  --items "$R/round8-holdout/results/dataset_items.csv" \
  --baseline "$R/round8-holdout/results/upstream_baseline.csv" \
  --raw-root bin/qoi-next-research/data/round8/raw \
  --out-csv "$OUT/round8_holdout.csv" \
  --mode-csv "$OUT/round8_mode_stats.csv" \
  --trace-csv "$OUT/round8_trace.csv" \
  --dump-dir "$B/streams/round8" \
  > "$B/results/round8.stdout" 2> "$B/results/round8.stderr"

taskset -c "$CPU" "$B/yuv8_tool" dump-main \
  --i420 bin/qoi-next-research/review-rate7/i420.csv \
  --streams "$R/rate8/results/streams.csv" \
  --holdout "$R/rate8/results/holdout_actual.csv" \
  --raw-root bin/qoi-next-research/data/round6/raw \
  --raw-root bin/qoi-next-research/data/round7/raw \
  --dump-dir "$B/streams/main" \
  > "$B/results/dump_main.stdout" 2> "$B/results/dump_main.stderr"

python3 "$R/yuv8/src/make_manifest.py"
python3 "$R/yuv8/src/analyze.py" > "$B/results/analyze.stdout" 2> "$B/results/analyze.stderr"

cat "$B/results/verify.stdout" "$B/results/errors.stdout" "$B/results/round8.stdout" "$B/results/bench.stdout" "$B/results/analyze.stdout"
