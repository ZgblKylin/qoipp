#!/usr/bin/env bash
# 在 QEMU_CPU=cortex-a76 下运行任意一个 AArch64 ELF，并保存 stdout/stderr/退出码。
# 用法：ARM64_RUN_TIMEOUT=60 bash research/qoi-next/arm64/run_under_qemu.sh [--out-dir DIR] -- <bin> [args...]
# 环境变量：ARM64_CPU（默认 cortex-a76）、ARM64_RUN_TIMEOUT（默认 180 秒）。
set -u
SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
# shellcheck source=common.sh
source "$SCRIPT_DIR/common.sh"
ROOT_DIR=$(arm64_repo_root)
OUT_DIR="$ROOT_DIR/research/qoi-next/arm64/logs/manual"
while [ "$#" -gt 0 ]; do
  case "$1" in
    --out-dir) OUT_DIR="$2"; shift 2 ;;
    --) shift; break ;;
    *) echo "unknown argument: $1" >&2; exit 2 ;;
  esac
done
if [ "$#" -lt 1 ]; then echo 'usage: run_under_qemu.sh [--out-dir DIR] -- <bin> [args...]' >&2; exit 2; fi
mkdir -p "$OUT_DIR"
LABEL=$(basename "$1")
arm64_run "$LABEL" "$OUT_DIR/$LABEL.stdout" "$OUT_DIR/$LABEL.stderr" -- "$@" > "$OUT_DIR/$LABEL.run.log"
RC=$?
cat "$OUT_DIR/$LABEL.run.log"
exit "$RC"
