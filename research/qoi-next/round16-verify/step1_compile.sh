#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16
E=research/qoi-next/c99ref16
mkdir -p "$B/logs" "$B/obj"
echo '== strict compile own TU (header only + selftest) =='
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/tests/test_qnc3.c" -o "$B/obj/test_qnc3_strict.o" 2> "$B/logs/strict_compile_own.txt"; echo "gcc_strict_exit=$?" | tee -a "$B/logs/strict_compile_own.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3_own" 2>> "$B/logs/strict_compile_own.txt"; echo "gcc_link_exit=$?" | tee -a "$B/logs/strict_compile_own.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/real_check.c" -o "$B/real_check_own" 2> "$B/logs/strict_compile_real.txt"; echo "gcc_real_exit=$?" | tee -a "$B/logs/strict_compile_real.txt"
echo '== forbidden tokens =='
grep -nE '__int128|__builtin|typeof|__attribute__|\basm\b|__asm' "$E/qoi_next.h" || echo none
echo '== all file-scope static declarations (no parenthesis) =='
grep -nE '^static ' "$E/qoi_next.h" | grep -v '(' || echo none
echo '== includes =='
grep -nE '^#include' "$E/qoi_next.h"
echo '== object symbols (writable data/bss) =='
nm -a "$B/obj/test_qnc3_strict.o" | grep -E ' [bBdD] ' || echo 'no writable data/bss symbols'
echo '== object sections =='
size -A "$B/obj/test_qnc3_strict.o" | head -20
echo '== run O2 self-test =='
"$B/test_qnc3_own" | tee "$B/logs/test_qnc3_own.txt"; echo "exit=${PIPESTATUS[0]}"
echo '== hashes =='
sha256sum "$B/test_qnc3_own" "$E/qoi_next.h" "$E/tests/test_qnc3.c"
echo '== aarch64 strict compile =='
aarch64-linux-gnu-gcc --version | head -1
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3_a64" 2> "$B/logs/aarch64_compile.txt"; echo "aarch64_exit=$?" | tee -a "$B/logs/aarch64_compile.txt"
file "$B/test_qnc3_a64"
echo '== aarch64 undefined symbols =='
aarch64-linux-gnu-nm -u "$B/test_qnc3_a64" | head -30
echo '== qemu binfmt run =='
timeout 300 "$B/test_qnc3_a64" > "$B/logs/test_qnc3_a64_qemu.txt" 2>&1; echo "qemu_run_exit=$?" | tee -a "$B/logs/test_qnc3_a64_qemu.txt"
tail -3 "$B/logs/test_qnc3_a64_qemu.txt"
