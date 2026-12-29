#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
E=research/qoi-next/c99ref16
V=research/qoi-next/round16-verify
echo '== ASan/UBSan build =='
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -I"$E" "$V/verify_qnc3.c" -o "$B/verify_qnc3_san" 2> "$B/logs/verify_san_compile.txt"; echo "san_compile_exit=$?" | tee -a "$B/logs/verify_san_compile.txt"; cat "$B/logs/verify_san_compile.txt"
if [ -x "$B/verify_qnc3_san" ]; then
  echo '== run full ASan/UBSan harness =='
  ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/verify_qnc3_san" > "$V/logs_verify_san.txt" 2>&1; echo "san_exit=$?" | tee -a "$V/logs_verify_san.txt"
  tail -20 "$V/logs_verify_san.txt"
fi
echo '== aarch64 static harness =='
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$V/verify_qnc3.c" -o "$B/verify_qnc3_a64_static" 2> "$B/logs/verify_a64_compile.txt"; echo "a64_compile_exit=$?" | tee -a "$B/logs/verify_a64_compile.txt"
if [ -x "$B/verify_qnc3_a64_static" ]; then
  echo '== run quick harness under QEMU aarch64 =='
  VERIFY_QUICK=1 timeout 900 "$B/verify_qnc3_a64_static" > "$V/logs_verify_a64_qemu_quick.txt" 2>&1; echo "a64_qemu_exit=$?" | tee -a "$V/logs_verify_a64_qemu_quick.txt"
  tail -5 "$V/logs_verify_a64_qemu_quick.txt"
fi
