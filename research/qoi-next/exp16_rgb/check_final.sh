#!/bin/bash
# Final EX16 RGB/RGBA variant correctness / sanitizer reproduction.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
M=research/qoi-next/perf14/manifests
FINAL="-DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 -DEX16RGB_CACHE_KIND0=0 -DEX16RGB_CACHE_PAL=0"
CFLAGS="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror"
mkdir -p "$B"
gcc $CFLAGS $FINAL -I "$E" "$E/tests_ex16_rgb.c" -o "$B/tests_final_san"
gcc $CFLAGS $FINAL -I "$E" "$E/real_check.c" -o "$B/real_final_san"
gcc -std=c99 -O2 -Wall -Wextra -Werror $FINAL -I "$E" "$E/real_check.c" -o "$B/real_final"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_final_san" > "$B/final_tests_san.log" 2>&1; echo "final_tests_san_exit=$? $(tail -2 "$B/final_tests_san.log" | tr '\n' ' ')"
"$B/real_final_san" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv" > "$B/final_real_san.log" 2>&1; echo "final_real_san_exit=$? $(tail -1 "$B/final_real_san.log")"
"$B/real_final" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv"
