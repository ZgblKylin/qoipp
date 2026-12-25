#!/usr/bin/env bash
set -euo pipefail
ROOT=/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
cd "$ROOT"
B=bin/qoi-next-research/build-isa-opt/base_sse2
"$B/isa_bench" --sha-selftest
taskset -c 5 "$B/isa_bench" --cpu 5 --round 0 --samples 3 --warmup 1 --scenarios photo/nv12 --out research/qoi-next/isa-opt/results/smoke_base.json

