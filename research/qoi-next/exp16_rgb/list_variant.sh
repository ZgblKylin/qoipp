#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
variant=${1:?variant}; shift
gcc -std=c99 -O2 -DEX16RGB_COUNTERS $* -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_$variant"
for m in rgb_full59 rgba_full148 bear_rgba new4_rgba rgb_strat rgba_strat; do
  "$B/mode_stats_$variant" "$M/$m.tsv" --list > "$B/list_${variant}_$m.txt"
done
echo built $variant
