#!/bin/bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; E=research/qoi-next/c99ref16; V=research/qoi-next/round16-verify
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$V/batch_decode.c" -o "$B/batch_decode" || exit 1
timeout 300 python3 -B "$V/diff_fuzz.py" "$B/dump_cross" "$B/batch_decode" | tee "$V/diff_fuzz.txt"; echo "diff_exit=${PIPESTATUS[0]}" | tee -a "$V/diff_fuzz.txt"