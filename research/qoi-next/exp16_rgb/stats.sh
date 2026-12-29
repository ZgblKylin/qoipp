#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
gcc -std=c99 -O2 -Wall -Wextra -DEX16RGB_COUNTERS -I "$E" "$E/mode_stats.c" -o "$B/mode_stats"
gcc -O2 -std=c99 -I third_party "$E/qoi_stats.c" -o "$B/qoi_stats"
run() { echo "=== $1 $2"; "$B/mode_stats" "$M/$1.tsv" "$2"; "$B/qoi_stats" "$M/$1.tsv" "$2"; }
run rgb_full59 r8screen08
run rgb_full59 r8screen15
run rgba_full148 r10a10
run rgba_full148 r11a09
run rgba_full148 r11a10
run bear_rgba r13n00
run rgba_strat syn_icon_antialiased
run rgba_strat syn_sprite_flat
