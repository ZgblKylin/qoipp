#!/bin/bash
# QNC3 correctness reproduction: O2 + ASan/UBSan, synthetic + real manifests.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/c99ref16
B=bin/qoi-next-research/build-ref16
M=research/qoi-next/perf14/manifests
mkdir -p "$B/logs" "$E/results"
SAN='-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror'
gcc $SAN -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3_san"
gcc $SAN -I"$E" "$E/tests/real_check.c" -o "$B/real_check_san"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/test_qnc3_san" > "$E/results/test_san.txt" 2>&1
echo "tests_san_exit=$? $(tail -1 "$E/results/test_san.txt")"
"$B/real_check_san" "$M/i420_strat.tsv" "$M/yuva_strat.tsv" "$M/rgb_strat.tsv" "$M/rgba_strat.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" "$M/bear_rgba.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" "$M/new4_rgba.tsv" > "$E/results/real_san.txt" 2>&1
echo "real_san_exit=$? $(tail -1 "$E/results/real_san.txt")"
"$B/real_check" "$M/i420_strat.tsv" "$M/yuva_strat.tsv" "$M/rgb_strat.tsv" "$M/rgba_strat.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" "$M/bear_rgba.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" "$M/new4_rgba.tsv" > "$E/results/real_o2_small.txt" 2>&1
echo "real_o2_small_exit=$? $(tail -1 "$E/results/real_o2_small.txt")"
