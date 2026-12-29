#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp17-grammar
for v in v2_A v2_B v2_C v2_A_b2r_open v2_B_b2r_open; do
  gcc -O2 -std=gnu99 -Wall -Wextra -Ithird_party -Iresearch/qoi-next/exp17_grammar/variants -DBENCH_HEADER="\"$v.h\"" research/qoi-next/exp17_grammar/tests/bench_v2.c -o "$B/bench_$v" 2> "$B/build_$v.log"
  echo "built $v"
done