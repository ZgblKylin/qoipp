#!/bin/bash
set -eo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
S=research/qoi-next/simd17
B=bin/qoi-next-research/build-simd17
python3 -B "$S/tools/run_ptx_probe.py" "$B/qn_cuda_smoke_clang.ptx" | tee "$S/results/cuda_ptx_run.txt"