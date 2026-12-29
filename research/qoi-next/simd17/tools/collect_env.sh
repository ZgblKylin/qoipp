#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
S=research/qoi-next/simd17
{
  echo "date=$(date -Iseconds)"
  echo "pwd=$(pwd)"
  echo "kernel=$(uname -a)"
  echo "cpu_model=$(grep -m1 'model name' /proc/cpuinfo | cut -d: -f2- | sed 's/^ //')"
  echo "nproc=$(nproc)"
  echo "avx2_flag=$(grep -m1 -o 'avx2' /proc/cpuinfo || true)"
  echo "gcc=$(gcc --version | head -1)"
  echo "gxx=$(g++ --version | head -1)"
  echo "aarch64_gcc=$(aarch64-linux-gnu-gcc --version | head -1)"
  echo "qemu_recorded=$(head -1 research/qoi-next/exp16_port/results/qemu_version.txt)"
  echo "qemu_binfmt=$(tr '\n' ';' < /proc/sys/fs/binfmt_misc/aarch64)"
  echo "wsl_nvcc=$(command -v nvcc || echo MISSING)"
  echo "c99ref16_sha256=$(sha256sum research/qoi-next/c99ref16/qoi_next.h | cut -d' ' -f1)"
  echo "simd17_files_sha256:"
  sha256sum "$S/kernels/"* "$S/tests/"* "$S/build.sh" "$S/ablation/make_variants.py" "$S/ablation/ablate_run.c" "$S/ablation/analyze.py" 2>/dev/null | sort -k2
} > "$S/results/env.txt"
cat "$S/results/env.txt"