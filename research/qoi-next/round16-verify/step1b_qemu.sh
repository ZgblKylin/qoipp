#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
E=research/qoi-next/c99ref16
echo '== aarch64 static strict compile =='
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3_a64_static" 2> "$B/logs/aarch64_static_compile.txt"; echo "aarch64_static_exit=$?" | tee -a "$B/logs/aarch64_static_compile.txt"
file "$B/test_qnc3_a64_static"
echo '== static aarch64 qemu run =='
timeout 600 "$B/test_qnc3_a64_static" > "$B/logs/test_qnc3_a64_static_qemu.txt" 2>&1; echo "qemu_static_exit=$?" | tee -a "$B/logs/test_qnc3_a64_static_qemu.txt"
tail -3 "$B/logs/test_qnc3_a64_static_qemu.txt"
echo '== qemu version via binfmt held interpreter =='
( "$B/test_qnc3_a64_static" >/dev/null 2>&1 & pid=$!; sleep 0.2; cp /proc/$pid/exe "$B/qemu_aarch64_copied" 2>/dev/null || true; wait $pid ) ; "$B/qemu_aarch64_copied" --version 2>&1 | head -2
sha256sum "$B/qemu_aarch64_copied" 2>/dev/null
echo '== aarch64 static undefined symbols =='
aarch64-linux-gnu-nm -u "$B/test_qnc3_a64_static" | head
echo '== x86 static? check no libgcc helpers in aarch64 object =='
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/tests/test_qnc3.c" -o "$B/obj/test_qnc3_a64.o" 2>> "$B/logs/aarch64_static_compile.txt"
aarch64-linux-gnu-nm -u "$B/obj/test_qnc3_a64.o"
