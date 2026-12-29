#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
gcc -std=c99 -O2 -DEX16RGB_COUNTERS -DEX16RGB_B2=1 -DEX16RGB_B2R=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_b2rmg0"
while [ $# -ge 2 ]; do
  echo "=== $1 $2"
  "$B/mode_stats_b2rmg0" "$M/$1.tsv" "$2" | grep -E '^item|^groups|^byte|^b2|^blocks|^stream'
  "$B/qoi_stats" "$M/$1.tsv" "$2" | head -1
  shift 2
done
