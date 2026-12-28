#!/usr/bin/env bash
set -euo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
V=bin/qoi-next-research/round13-verify/stream13
$V/verify_stream13 matrix $V/manifest.tsv rgba $V/matrix_rgba.csv > $V/matrix_rgba.log 2>&1
echo RGBA_DONE
$V/verify_stream13 matrix $V/manifest.tsv i420 $V/matrix_i420.csv > $V/matrix_i420.log 2>&1
echo I420_DONE
