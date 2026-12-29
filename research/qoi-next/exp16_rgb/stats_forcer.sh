#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
gcc -std=c99 -O2 -DEX16RGB_COUNTERS -DEX16RGB_B2R=1 -DEX16RGB_FORCE_R=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_forcer"
run() { echo "=== $1 $2"; "$B/mode_stats_forcer" "$M/$1.tsv" "$2" | grep -E '^item|^groups|^byte|^b2|^stream'; "$B/qoi_stats" "$M/$1.tsv" "$2" | head -1; }
run rgba_full148 r11a10
run rgba_full148 r11a24
run rgba_full148 real_icon_family
run rgba_full148 r10a60
run rgba_full148 r9a14
run rgb_full59 r8screen08
