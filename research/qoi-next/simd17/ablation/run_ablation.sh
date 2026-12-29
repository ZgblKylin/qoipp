#!/bin/bash
# Build and run the CUDA/SIMT compatibility byte ablations on 14 manifests (762 items).
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
S=research/qoi-next/simd17
B=bin/qoi-next-research/build-simd17
mkdir -p "$B/ablation" "$S/results"
python3 -B "$S/ablation/make_variants.py"
for v in base rowzero strip64 combined; do
    gcc -std=c99 -O2 -Wall -Wextra -Werror -I"$S/ablation/work" -DQN_HEADER=\"qoi_next_$v.h\" "$S/ablation/ablate_run.c" -o "$B/ablation/ablate_$v" 2> "$S/results/compile_ablate_$v.log"
    echo "compile $v warnings_bytes=$(wc -c < "$S/results/compile_ablate_$v.log")"
done
for v in base rowzero strip64; do
    echo "run $v ..."
    "$B/ablation/ablate_$v" "$S/results/ablation_$v.csv" 2> "$S/results/ablation_$v.log"
    tail -n 1 "$S/results/ablation_$v.log"
done
python3 -B "$S/ablation/analyze.py"
