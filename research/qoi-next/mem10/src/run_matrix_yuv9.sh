#!/usr/bin/env bash
# Run the YUV9 real-stream matrix in ${MEM10_SHARDS:-8} shards then merge CSV.
set -u
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-mem10
R=research/qoi-next/mem10
N="${MEM10_SHARDS:-8}"
mkdir -p "$B/shards" "$B/streams/yuv9"
pids=()
for i in $(seq 0 $((N-1))); do
  ./$B/mem10_tool matrix-yuv9 \
    --i420 bin/qoi-next-research/review-rate8/i420.csv \
    --raw-root bin/qoi-next-research/data/round6/raw \
    --raw-root bin/qoi-next-research/data/round7/raw \
    --raw-root bin/qoi-next-research/data/round8/raw \
    --raw-root bin/qoi-next-research/data/round8/ui_control/raw \
    --video-items research/qoi-next/round9-newdata/results/video_items.csv \
    --video-flags research/qoi-next/yuv9/results/round9_newdata_flags7.csv \
    --video-raw-root bin/qoi-next-research/data/round9/video \
    --shard-count "$N" --shard-index "$i" \
    --out "$B/shards/yuv9_$i.csv" \
    --dump-dir "$B/streams/yuv9" \
    > "$B/shards/yuv9_$i.stdout" 2> "$B/shards/yuv9_$i.stderr" &
  pids+=("$!")
done
fail=0
for p in "${pids[@]}"; do wait "$p" || fail=1; done
for i in $(seq 0 $((N-1))); do cat "$B/shards/yuv9_$i.stdout" 2>/dev/null || true; done
if [ "$fail" != 0 ]; then echo 'YUV9 shard failure' >&2; exit 1; fi
python3 "$R/src/merge_csv.py" "$R/results/matrix_yuv9.csv" "$B/shards/yuv9_*.csv"
