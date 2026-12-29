#!/bin/bash
# exp18-yuv correctness reproduction: O2 tests + ASan/UBSan synthetic + 116-item sanitizer sample.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp18_yuv
B=bin/qoi-next-research/build-exp18-yuv
M=research/qoi-next/perf14/manifests
R=research/qoi-next/c99ref16
mkdir -p "$B/logs" "$E/results"
SAN='-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror'
gcc $SAN -I"$E" "$E/tests_exp18_yuv.c" -o "$B/tests_exp18_yuv_san"
gcc $SAN -I"$E" "$E/real_check.c" -o "$B/real_check_san"
gcc $SAN -I"$R" "$R/tests/real_check.c" -o "$B/ref16_real_check_san"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_exp18_yuv_san" > "$E/results/tests_san.txt" 2>&1
echo "tests_san exit=$? $(tail -1 "$E/results/tests_san.txt")"
# 116-item sample: YUV 67 items through exp18_yuv, RGB/RGBA 49 items through ref16 (unchanged).
"$B/real_check_san" "$M/i420_strat.tsv" "$M/yuva_strat.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" > "$E/results/real_san_yuv67.txt" 2>&1
echo "real_san_yuv67 exit=$? $(tail -1 "$E/results/real_san_yuv67.txt")"
"$B/ref16_real_check_san" "$M/rgb_strat.tsv" "$M/rgba_strat.tsv" "$M/new4_rgba.tsv" "$M/bear_rgba.tsv" > "$E/results/real_san_rgb49.txt" 2>&1
echo "real_san_rgb49 exit=$? $(tail -1 "$E/results/real_san_rgb49.txt")"
"$B/real_check" "$M/i420_full320.tsv" "$M/i420_strat.tsv" "$M/yuva_full119.tsv" "$M/yuva_strat.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" > "$E/results/real_o2_yuv.txt" 2>&1
echo "real_o2_yuv exit=$? $(tail -1 "$E/results/real_o2_yuv.txt")"
