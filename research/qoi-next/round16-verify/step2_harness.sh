#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
E=research/qoi-next/c99ref16
V=research/qoi-next/round16-verify
mkdir -p "$B/logs" "$B/dump_cross"
echo '== compile harness O2 =='
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$V/verify_qnc3.c" -o "$B/verify_qnc3" 2> "$B/logs/verify_compile.txt"; echo "compile_exit=$?" | tee -a "$B/logs/verify_compile.txt"; cat "$B/logs/verify_compile.txt"
if [ -x "$B/verify_qnc3" ]; then
  echo '== run full O2 harness (with dump) =='
  rm -f "$B/dump_cross"/*
  ( time "$B/verify_qnc3" "$B/dump_cross" ) > "$V/logs_verify_o2.txt" 2>&1; echo "o2_exit=$?" | tee -a "$V/logs_verify_o2.txt"
  tail -8 "$V/logs_verify_o2.txt"
fi
