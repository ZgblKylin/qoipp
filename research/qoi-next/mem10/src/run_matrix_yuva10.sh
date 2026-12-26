#!/usr/bin/env bash
# Run the YUVA10 real-stream matrix in ${MEM10_SHARDS:-8} shards then merge CSV.
set -u
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-mem10
R=research/qoi-next/mem10
N="${MEM10_SHARDS:-8}"
mkdir -p "$B/shards" "$B/streams/yuva10"
pids=()
for i in $(seq 0 $((N-1))); do
  ./$B/mem10_tool matrix-yuva10 \
    --items research/qoi-next/alpha9/items_alpha9.tsv \
    --alpha-csv bin/qoi-next-research/review-rate9/alpha.csv \
    --actual-dir bin/qoi-next-research/build-yuva10/streams \
    --shard-count "$N" --shard-index "$i" \
    --out "$B/shards/yuva10_$i.csv" \
    --dump-dir "$B/streams/yuva10" \
    > "$B/shards/yuva10_$i.stdout" 2> "$B/shards/yuva10_$i.stderr" &
  pids+=("$!")
done
fail=0
for p in "${pids[@]}"; do wait "$p" || fail=1; done
for i in $(seq 0 $((N-1))); do cat "$B/shards/yuva10_$i.stdout" 2>/dev/null || true; done
if [ "$fail" != 0 ]; then echo 'YUVA10 shard failure' >&2; exit 1; fi
python3 "$R/src/merge_csv.py" "$R/results/matrix_yuva10.csv" "$B/shards/yuva10_*.csv"
