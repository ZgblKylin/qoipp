#!/bin/bash
set -eo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
S=research/qoi-next/simd17
B=bin/qoi-next-research/build-simd17
for i in 2 3; do
  echo "loadavg before run$i: $(cat /proc/loadavg)" > "$S/results/bench_avx2_cpu13_run$i.txt"
  taskset -c 13 "$B/bench_kernel" >> "$S/results/bench_avx2_cpu13_run$i.txt"
  echo "loadavg after run$i: $(cat /proc/loadavg)" >> "$S/results/bench_avx2_cpu13_run$i.txt"
done
for f in "$S/results/bench_avx2_cpu13.txt" "$S/results/bench_avx2_cpu13_run2.txt" "$S/results/bench_avx2_cpu13_run3.txt"; do
  echo "== $f"
  grep '^BENCH' "$f" | awk '{print $2, $5, $9}'
done