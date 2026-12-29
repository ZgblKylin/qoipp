#!/bin/bash
# EX15 correctness / sanitizer reproduction. Run from anywhere in WSL.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp15
E=research/qoi-next/exp15
CFLAGS="-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Werror"
mkdir -p "$B"
gcc $CFLAGS -I "$E" "$E/tests_ex15.c" -o "$B/tests_ex15_san"
gcc $CFLAGS -I "$E" "$E/real_check.c" -o "$B/real_check_san"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_ex15_san" > "$B/tests_ex15_san.log" 2>&1
echo "tests_san_exit=$? $(tail -1 "$B/tests_ex15_san.log")"
"$B/real_check_san" research/qoi-next/perf14/manifests/i420_strat.tsv > "$B/real_check_san.log" 2>&1
echo "real_san_exit=$? $(tail -1 "$B/real_check_san.log")"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" "$E/real_check.c" -o "$B/real_check"
"$B/real_check" research/qoi-next/perf14/manifests/i420_strat.tsv
