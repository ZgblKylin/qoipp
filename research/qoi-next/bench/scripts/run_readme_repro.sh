#!/usr/bin/env bash
# Reproduce the README qoipp/qoypp benchmark case set on this machine.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
BIN="${1:-bin/qoi-next-research/build/bench-a/codec_compare}"
OUT="${2:-research/qoi-next/bench/baseline}"
"$BIN" --size 1024 --samples 25 --cpu 0 \
  --cases photo_4ch,ui_4ch,gradient_3ch,noise_4ch,alpha_4ch \
  --qoy-pairs photo:nv12,photo:yuv420p,ui:nv12,gradient:nv12,noise:nv12,alpha:yuva420p \
  --report "$OUT/codec_compare_readme_repro.md" 2> "$OUT/codec_compare_readme_repro.stderr.log"
echo "readme_repro_done=$?"
cat /proc/loadavg
