#!/usr/bin/env bash
# prefix11 one-click reproduction (WSL bash). Writes only
# research/qoi-next/prefix11/ and ignored bin/qoi-next-research/build-prefix11/.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"
cd "$ROOT" || exit 1
R=research/qoi-next/prefix11
B=bin/qoi-next-research/build-prefix11
OUT="$R/results"
NY="${PREFIX11_YUVA_SHARDS:-4}"
N9="${PREFIX11_YUV9_SHARDS:-8}"
mkdir -p "$B/shards" "$B/streams" "$OUT"
rm -rf "$B/streams/yuva" "$B/streams/yuv9"
rm -f "$B"/shards/yuv9_* "$B"/shards/yuva_*
{
  echo "date=$(date -Is)"
  echo "uname=$(uname -a)"
  echo "g++=$(g++ --version | head -1)"
  echo "python3=$(python3 --version 2>&1)"
  echo "build=-std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wno-mismatched-new-delete"
  echo "include=-Iresearch/qoi-next/prefix11/src -Iresearch/qoi-next/yuv9/src -Iresearch/qoi-next/yuva10 -Iresearch/qoi-next/yuva11"
  echo "note=scalar prototype only; no throughput/RSS/SIMD/CUDA claims; design-set regression only"
} > "$OUT/ENV.txt"

g++ -std=c++20 -O2 -Wall -Wextra -Wpedantic -Wshadow -Wno-mismatched-new-delete \
  -Iresearch/qoi-next/prefix11/src -Iresearch/qoi-next/yuv9/src -Iresearch/qoi-next/yuva10 -Iresearch/qoi-next/yuva11 \
  -o "$B/prefix11_tool" "$R/src/prefix11_tool.cpp" 2> "$B/compile.log" || { cat "$B/compile.log"; exit 1; }
g++ -std=c++20 -O2 -w -Iresearch/qoi-next/prefix11/src -o "$B/sizeof_probe" "$R/tests/sizeof_probe.cpp" || exit 1
"$B/sizeof_probe" > "$OUT/sizeof.csv"

"$B/prefix11_tool" selftest --out "$OUT/selftest.csv" > "$OUT/selftest.log" 2>&1
rc_selftest=$?
"$B/prefix11_tool" boundary --out "$OUT/boundary.csv" > "$OUT/boundary.log" 2>&1
rc_boundary=$?
cat "$OUT/selftest.log" "$OUT/boundary.log"

pids=()
for i in $(seq 0 $((NY-1))); do
  ./"$B/prefix11_tool" matrix-yuva10 \
    --items-tsv research/qoi-next/alpha9/items_alpha9.tsv \
    --new-items-csv research/qoi-next/round10-newdata/results/newdata_items.csv \
    --new-raw-root bin/qoi-next-research/build-round10-newdata/raw \
    --item-set all --profiles flags7,qnc2base,qnc2rowrun,qnc2gap8 \
    --actual-gap8-dir bin/qoi-next-research/build-yuva11/streams \
    --shard-count "$NY" --shard-index "$i" \
    --out "$B/shards/yuva_$i.csv" --dump-dir "$B/streams/yuva" \
    > "$B/shards/yuva_$i.stdout" 2> "$B/shards/yuva_$i.stderr" &
  pids+=("$!")
done
for i in $(seq 0 $((N9-1))); do
  ./"$B/prefix11_tool" matrix-yuv9 \
    --i420 bin/qoi-next-research/review-rate8/i420.csv \
    --raw-root bin/qoi-next-research/data/round6/raw \
    --raw-root bin/qoi-next-research/data/round7/raw \
    --raw-root bin/qoi-next-research/data/round8/raw \
    --raw-root bin/qoi-next-research/data/round8/ui_control/raw \
    --video-items research/qoi-next/round9-newdata/results/video_items.csv \
    --video-flags research/qoi-next/yuv9/results/round9_newdata_flags7.csv \
    --video-raw-root bin/qoi-next-research/data/round9/video \
    --shard-count "$N9" --shard-index "$i" \
    --out "$B/shards/yuv9_$i.csv" --dump-dir "$B/streams/yuv9" \
    > "$B/shards/yuv9_$i.stdout" 2> "$B/shards/yuv9_$i.stderr" &
  pids+=("$!")
done
fail=0; for p in "${pids[@]}"; do wait "$p" || fail=1; done
{
  for i in $(seq 0 $((NY-1))); do cat "$B/shards/yuva_$i.stdout"; cat "$B/shards/yuva_$i.stderr" >&2; done
} > "$OUT/matrix_yuva10.log" 2> "$B/shards/yuva_errors.log"
{
  for i in $(seq 0 $((N9-1))); do cat "$B/shards/yuv9_$i.stdout"; cat "$B/shards/yuv9_$i.stderr" >&2; done
} > "$OUT/matrix_yuv9.log" 2> "$B/shards/yuv9_errors.log"
cat "$B/shards/yuva_errors.log" "$B/shards/yuv9_errors.log" > "$OUT/matrix_errors.log"

python3 "$R/tests/merge_csv.py" "$OUT/matrix_yuva10.csv" "$B"/shards/yuva_*.csv || exit 1
python3 "$R/tests/merge_csv.py" "$OUT/matrix_yuv9.csv" "$B"/shards/yuv9_*.csv || exit 1
python3 "$R/tests/aggregate.py"
python3 "$R/tests/summarize.py"
rc_summary=$?
echo "rc_selftest=$rc_selftest rc_boundary=$rc_boundary matrix_fail=$fail rc_summary=$rc_summary"
if [ "$rc_selftest" != 0 ] || [ "$rc_boundary" != 0 ] || [ "$fail" != 0 ] || [ "$rc_summary" != 0 ]; then exit 1; fi
echo 'prefix11 run_all complete'
