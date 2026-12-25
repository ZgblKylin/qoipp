#!/usr/bin/env bash
# Re-run the round-3 shared-tag tests, three benchmark rounds and the
# supplementary scenarios.  Builds into bin/qoi-next-research/build-shared-tag.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
cd "$ROOT"
B="$ROOT/bin/qoi-next-research/build-shared-tag"
R="$ROOT/research/qoi-next/shared-tag/results"
mkdir -p "$B" "$R"
bash research/qoi-next/shared-tag/build.sh -O2 all
stdbuf -o0 -e0 "$B/sharedtag_test" > "$R/test_output.txt" 2>&1
tail -1 "$R/test_output.txt"
for n in 1 2 3; do
  taskset -c 1 "$B/sharedtag_bench" --samples 25 --warmup 3 --cpu 1 \
    --scenarios photo/nv12,photo/i420,noise/nv12 \
    --out "$R/bench_round$n.json"
done
taskset -c 1 "$B/sharedtag_bench" --samples 25 --warmup 3 --cpu 1 \
  --scenarios ui/nv12,ui/i420,gradient/nv12,real/win_img28/nv12,real/win_img28/i420 \
  --out "$R/bench_supplementary.json"
python3 research/qoi-next/shared-tag/summarize.py \
  "$R/bench_round1.json" "$R/bench_round2.json" "$R/bench_round3.json" "$R/bench_supplementary.json"
