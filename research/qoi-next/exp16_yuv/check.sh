#!/bin/bash
# EX16 YUV correctness / sanitizer reproduction. Run from anywhere in WSL.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-yuv
E=research/qoi-next/exp16_yuv
M=research/qoi-next/perf14/manifests
CFLAGS='-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror'
mkdir -p "$B"
gcc $CFLAGS -I "$E" "$E/tests_ex16.c" -o "$B/tests_ex16_san"
gcc $CFLAGS -I "$E" "$E/real_check.c" -o "$B/real_check_san"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_ex16_san" > "$B/san_tests.log" 2>&1
echo "tests_san_exit=$? $(tail -1 "$B/san_tests.log")"
"$B/real_check_san" "$M/i420_strat.tsv" "$M/yuva_strat.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" > "$B/san_real.log" 2>&1
echo "real_san_exit=$? $(tail -1 "$B/san_real.log")"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/real_check.c" -o "$B/real_check"
"$B/real_check" "$M/i420_strat.tsv" "$M/yuva_strat.tsv" "$M/bear_i420.tsv" "$M/bear_yuva.tsv" "$M/new4_i420.tsv" "$M/new4_yuva.tsv" | tee "$B/real_o2.log"
