#!/usr/bin/env bash
# Reproduce YUV9: build, oracle parity, 8-config 306-stream matrix, boundary/errors,
# version-rejection checks, tailTagRow stream export/SHA manifests, round9-newdata supplement.
# Run with: bash research/qoi-next/yuv9/src/run_all.sh   (WSL/Linux; writes only ignored bin + research/qoi-next/yuv9)
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../../.." && pwd)"
cd "$ROOT"
B="bin/qoi-next-research/build-yuv9"
R="research/qoi-next"
OUT="$R/yuv9/results"
mkdir -p "$B/results" "$B/streams/tailTagRow" "$B/streams/round9_newdata_flags7" "$OUT"
CPU_COUNT="$(nproc 2>/dev/null || echo 1)"
RAW_ARGS="--raw-root bin/qoi-next-research/data/round6/raw --raw-root bin/qoi-next-research/data/round7/raw --raw-root bin/qoi-next-research/data/round8/raw --raw-root bin/qoi-next-research/data/round8/ui_control/raw"
I420="bin/qoi-next-research/review-rate8/i420.csv"

g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow \
  -o "$B/yuv9_tool" "$R/yuv9/src/yuv9_tool.cpp" > "$B/results/compile.log" 2>&1
cat "$B/results/compile.log"
{
  echo "date=$(date -Is)"
  echo "uname=$(uname -a)"
  echo "g++=$(g++ --version | head -1)"
  echo "cpu=$(grep -m1 'model name' /proc/cpuinfo | sed 's/^[^:]*: *//')"
  echo "build=-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow (scalar, no SIMD flags)"
  echo "matrix_jobs=8 parallel, single-threaded codec per config"
} > "$OUT/ENV.txt"

taskset -c $((4 % CPU_COUNT)) "$B/yuv9_tool" oracle \
  --i420 "$I420" $RAW_ARGS --out-csv "$B/results/oracle_bits.csv" \
  > "$B/results/oracle.stdout" 2> "$B/results/oracle.stderr"
cat "$B/results/oracle.stdout"

taskset -c $((4 % CPU_COUNT)) "$B/yuv9_tool" boundary \
  --out-csv "$B/results/boundary.csv" --summary-csv "$B/results/boundary_summary.csv" \
  > "$B/results/boundary.stdout" 2> "$B/results/boundary.stderr"
cat "$B/results/boundary.stdout"

taskset -c $((4 % CPU_COUNT)) "$B/yuv9_tool" errors \
  --out-csv "$B/results/errors.csv" --summary-csv "$B/results/errors_summary.csv" \
  --actual-csv "$B/results/errors_actual.csv" \
  > "$B/results/errors.stdout" 2> "$B/results/errors.stderr"
cat "$B/results/errors.stdout"

for m in 0 1 2 3 4 5 6 7; do
  extra=""
  if [ "$m" = 7 ]; then
    extra="--dump-dir $B/streams/tailTagRow --trace-item hphoto01 --trace-events $B/results/trace_events_hphoto01_flags7.csv"
  fi
  (
    taskset -c $(( (m + 4) % CPU_COUNT )) "$B/yuv9_tool" matrix --flags "$m" \
      --i420 "$I420" $RAW_ARGS --oracle-csv "$B/results/oracle_bits.csv" \
      --out-csv "$B/results/matrix_flags_$m.csv" $extra \
      > "$B/results/matrix_flags_$m.stdout" 2> "$B/results/matrix_flags_$m.stderr"
    echo $? > "$B/results/matrix_flags_$m.rc"
  ) &
done
wait
for m in 0 1 2 3 4 5 6 7; do
  rc="$(cat "$B/results/matrix_flags_$m.rc" 2>/dev/null || echo 1)"
  cat "$B/results/matrix_flags_$m.stdout"
  if [ "$rc" != 0 ]; then echo "matrix flags=$m failed rc=$rc" >&2; exit 1; fi
done

taskset -c $((4 % CPU_COUNT)) "$B/yuv9_tool" supplement \
  --items "$R/round9-newdata/results/video_items.csv" \
  --baseline "$R/round9-newdata/results/video_upstream_baseline.csv" \
  --raw-root bin/qoi-next-research/data/round9/video --flags 7 \
  --out-csv "$OUT/round9_newdata_flags7.csv" --dump-dir "$B/streams/round9_newdata_flags7" \
  > "$B/results/supplement.stdout" 2> "$B/results/supplement.stderr"
cat "$B/results/supplement.stdout"

g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow \
  -o "$B/yuv8_tool_legacy" "$R/yuv8/src/yuv8_tool.cpp" > "$B/results/legacy_compile.log" 2>&1
cat "$B/results/legacy_compile.log"
python3 "$R/yuv9/src/check_version_reject.py"

python3 "$R/yuv9/src/make_manifest.py"
python3 "$R/yuv9/src/analyze.py" > "$B/results/analyze.stdout" 2> "$B/results/analyze.stderr"
cat "$B/results/analyze.stdout"
