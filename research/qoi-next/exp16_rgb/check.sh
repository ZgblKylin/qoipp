#!/bin/bash
# EX16 RGB/RGBA correctness / sanitizer reproduction. Run from anywhere in WSL.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
CFLAGS="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror"
mkdir -p "$B"
gcc $CFLAGS -I "$E" "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_san"
gcc $CFLAGS -I "$E" -DEX16RGB_B2=1 "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_b2_san"
gcc $CFLAGS -I "$E" -DEX16RGB_B2R=1 "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_b2r_san"
gcc $CFLAGS -I "$E" "$E/real_check.c" -o "$B/real_check_san"
gcc $CFLAGS -I "$E" -DEX16RGB_B2=1 "$E/real_check.c" -o "$B/real_check_b2_san"
gcc $CFLAGS -I "$E" -DEX16RGB_B2R=1 "$E/real_check.c" -o "$B/real_check_b2r_san"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" "$E/real_check.c" -o "$B/real_check"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_ex16_rgb_san" > "$B/tests_san.log" 2>&1; echo "tests_san_exit=$? $(tail -2 "$B/tests_san.log" | tr '\n' ' ')"
"$B/tests_ex16_rgb_b2_san" > "$B/tests_b2_san.log" 2>&1; echo "tests_b2_san_exit=$? $(tail -2 "$B/tests_b2_san.log" | tr '\n' ' ')"
"$B/tests_ex16_rgb_b2r_san" > "$B/tests_b2r_san.log" 2>&1; echo "tests_b2r_san_exit=$? $(tail -2 "$B/tests_b2r_san.log" | tr '\n' ' ')"
"$B/tests_ex16_rgb" > "$B/tests_o2.log" 2>&1; echo "tests_o2_exit=$? $(tail -2 "$B/tests_o2.log" | tr '\n' ' ')"
M="research/qoi-next/perf14/manifests"
"$B/real_check_san" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv" > "$B/real_san.log" 2>&1; echo "real_san_exit=$? $(tail -1 "$B/real_san.log")"
"$B/real_check_b2_san" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv" > "$B/real_b2_san.log" 2>&1; echo "real_b2_san_exit=$? $(tail -1 "$B/real_b2_san.log")"
"$B/real_check_b2r_san" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv" > "$B/real_b2r_san.log" 2>&1; echo "real_b2r_san_exit=$? $(tail -1 "$B/real_b2r_san.log")"
"$B/real_check" "$M/rgb_full59.tsv" "$M/rgba_full148.tsv" "$M/bear_rgba.tsv" "$M/new4_rgba.tsv"
