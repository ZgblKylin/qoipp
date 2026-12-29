#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
S=research/qoi-next/simd17
B=bin/qoi-next-research/build-simd17
python3 -B "$S/ablation/make_variants.py"
cp "$S/ablation/work/qoi_next_rowzero_strip64.h" "$S/ablation/work/qoi_next_combined.h"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I"$S/ablation/work" -DQN_HEADER=\"qoi_next_combined.h\" "$S/ablation/ablate_run.c" -o "$B/ablation/ablate_combined" 2> "$S/results/compile_ablate_combined.log" || { echo compile_failed; cat "$S/results/compile_ablate_combined.log"; exit 1; }
"$B/ablation/ablate_combined" "$S/results/ablation_combined.csv" 2> "$S/results/ablation_combined.log"
tail -n 1 "$S/results/ablation_combined.log"
