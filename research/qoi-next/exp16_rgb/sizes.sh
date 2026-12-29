#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
tag=${1:-g0}
shift || true
extra="$@"
gcc -std=c99 -O2 -DEX16RGB_COUNTERS $extra -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_$tag"
for m in rgb_full59 rgba_full148 bear_rgba new4_rgba rgb_strat rgba_strat; do
  printf '%-14s ' "$m"
  "$B/mode_stats_$tag" "$M/$m.tsv" | grep '^items='
done
