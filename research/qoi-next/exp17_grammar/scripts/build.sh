#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
mkdir -p "$B"
echo '[tests O2]'
gcc -O2 -std=c99 -Wall -Wextra -Wshadow -Werror -Iresearch/qoi-next/exp17_grammar research/qoi-next/exp17_grammar/tests/tests_v2.c -o "$B/tests_v2"
echo '[tests ASan/UBSan]'
gcc -O1 -g -std=c99 -Wall -Wextra -Wshadow -Werror -fsanitize=address,undefined -fno-omit-frame-pointer -Iresearch/qoi-next/exp17_grammar research/qoi-next/exp17_grammar/tests/tests_v2.c -o "$B/tests_v2_san"
echo '[bench v2]'
gcc -O2 -std=gnu99 -Wall -Wextra -Ithird_party -Iresearch/qoi-next/exp17_grammar -DBENCH_HEADER='"qoi_next_v2.h"' research/qoi-next/exp17_grammar/tests/bench_v2.c -o "$B/bench_v2"
echo '[bench ref16]'
gcc -O2 -std=gnu99 -Wall -Wextra -Ithird_party -Iresearch/qoi-next/c99ref16 -DBENCH_HEADER='"qoi_next.h"' research/qoi-next/exp17_grammar/tests/bench_v2.c -o "$B/bench_ref16"
echo BUILD_OK