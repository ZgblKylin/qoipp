#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
gcc -std=c99 -O2 -DEX16RGB_COUNTERS -DEX16RGB_B2=1 -DEX16RGB_CACHE_ALL=1 -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_cacheall"
run() { echo "=== $1 $2"; "$B/mode_stats_cacheall" "$M/$1.tsv" "$2" | grep -E '^item|^b2|^stream_bytes'; }
run rgb_full59 r8screen08
run rgba_full148 r10a10
run rgba_full148 r11a09
run rgba_full148 r11a24
run bear_rgba r13n00
run rgba_strat syn_sprite_flat
