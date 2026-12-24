#!/usr/bin/env bash
# Build and run the memcpy reference benchmark on WSL x86-64 (CPU 0).
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
OUT="${1:-research/qoi-next/bench/baseline}"
mkdir -p "$OUT" bin/qoi-next-research/build/bench-a
g++ -std=c++14 -O2 -DNDEBUG -Wall -Wextra -Wpedantic \
  research/qoi-next/bench/src/bw_memcpy.cpp \
  -o bin/qoi-next-research/build/bench-a/bw_memcpy
bin/qoi-next-research/build/bench-a/bw_memcpy --cpu 0 --samples 25 --warmup 3 \
  --json "$OUT/memcpy_1024.json" | tee "$OUT/memcpy_1024.txt"
