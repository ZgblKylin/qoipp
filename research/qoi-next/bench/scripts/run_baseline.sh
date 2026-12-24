#!/usr/bin/env bash
# Stage A baseline: codec_compare qoypp (nv12, yuv420p) and qoipp (RGB/RGBA subset), 1024x1024, CPU 0.
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
BIN="${1:-bin/qoi-next-research/build/bench-a/codec_compare}"
OUT="${2:-research/qoi-next/bench/baseline}"
mkdir -p "$OUT"
"$BIN" --codec qoy --layouts nv12,yuv420p --cases photo,ui,gradient,noise,alpha \
  --size 1024 --samples 25 --warmup 3 --cpu 0 \
  --report "$OUT/codec_compare_qoy_nv12_yuv420p.md" 2> "$OUT/codec_compare_qoy.stderr.log"
echo "qoy_done=$?"
"$BIN" --codec qoi --cases photo_3ch,ui_3ch,gradient_3ch,noise_3ch,alpha_4ch \
  --size 1024 --samples 25 --warmup 3 --cpu 0 \
  --report "$OUT/codec_compare_qoi.md" 2> "$OUT/codec_compare_qoi.stderr.log"
echo "qoi_done=$?"
head -12 "$OUT/codec_compare_qoy_nv12_yuv420p.md"
echo ...
head -12 "$OUT/codec_compare_qoi.md"
wc -l "$OUT"/*.md
