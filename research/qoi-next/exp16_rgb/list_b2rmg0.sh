#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
gcc -std=c99 -O2 -DEX16RGB_COUNTERS -DEX16RGB_B2=1 -DEX16RGB_B2R=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 -I "$E" "$E/mode_stats.c" -o "$B/mode_stats_b2rmg0"
"$B/mode_stats_b2rmg0" "$M/rgb_full59.tsv" --list > "$B/list_rgb_full59.txt"
"$B/mode_stats_b2rmg0" "$M/rgba_full148.tsv" --list > "$B/list_rgba_full148.txt"
"$B/mode_stats_b2rmg0" "$M/bear_rgba.tsv" --list > "$B/list_bear_rgba.txt"
"$B/mode_stats_b2rmg0" "$M/new4_rgba.tsv" --list > "$B/list_new4_rgba.txt"
"$B/mode_stats_b2rmg0" "$M/rgb_strat.tsv" --list > "$B/list_rgb_strat.txt"
"$B/mode_stats_b2rmg0" "$M/rgba_strat.tsv" --list > "$B/list_rgba_strat.txt"
echo done
