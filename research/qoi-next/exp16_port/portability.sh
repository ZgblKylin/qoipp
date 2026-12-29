#!/bin/bash
# EX16 portability checks: strict ISO C99, aarch64 cross compile, QEMU runs, disasm/symbol audit, line counts.
set -u
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT" || exit 1
E=research/qoi-next/exp16_port
B=bin/qoi-next-research/build-exp16-port
P=$B/portability
X=$B/logs
mkdir -p "$P" "$X"
LOG=$P/portability.log
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
FAIL=0
mark() { printf '\n===== %s =====\n' "$*"; }
rc_of() { echo "rc=$?"; }

mark '0. environment'
date -u '+%Y-%m-%dT%H:%M:%SZ'
uname -a
cat /proc/loadavg
gcc --version | head -n 1
aarch64-linux-gnu-gcc --version | head -n 1
which qemu-aarch64 qemu-aarch64-static 2>&1 || true
ls -l /usr/bin/qemu-aarch64 2>&1 || true
cat /proc/sys/fs/binfmt_misc/aarch64 2>&1 || true
cat /proc/sys/fs/binfmt_misc/status 2>&1 || true

mark '1. EX15 strict ISO C99 compile (expected FAIL: unsigned __int128)'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I research/qoi-next/exp15 -x c -c research/qoi-next/exp15/ex15.h -o "$P/exp15_strict_x86.o" > "$P/ex15_strict_x86.log" 2>&1
RC_X86=$?; echo "x86-64 rc=$RC_X86"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I research/qoi-next/exp15 -x c -c research/qoi-next/exp15/ex15.h -o "$P/exp15_strict_a64.o" > "$P/ex15_strict_a64.log" 2>&1
RC_A64=$?; echo "aarch64 rc=$RC_A64"
echo "-- x86-64 first errors --"; head -n 12 "$P/ex15_strict_x86.log"
echo "-- aarch64 first errors --"; head -n 12 "$P/ex15_strict_a64.log"
if [ "$RC_X86" -eq 0 ] || [ "$RC_A64" -eq 0 ]; then echo 'NOTE: expected failure not reproduced'; FAIL=1; fi
grep -c 'ISO C does not support' "$P/ex15_strict_x86.log" > "$P/ex15_strict_x86_pedantic_count.txt"
grep -c 'ISO C does not support' "$P/ex15_strict_a64.log" > "$P/ex15_strict_a64_pedantic_count.txt"
echo "pedantic int128 errors: x86=$(cat "$P/ex15_strict_x86_pedantic_count.txt") a64=$(cat "$P/ex15_strict_a64_pedantic_count.txt")"

mark '2. EX15 gnu99 object symbols + aarch64 tests under QEMU'
gcc -std=gnu99 -O2 -Wall -Wextra -I research/qoi-next/exp15 -c research/qoi-next/exp15/tests_ex15.c -o "$P/tests_ex15_x86.o" > "$P/compile_tests_ex15_x86.log" 2>&1
echo "gnu99 x86-64 object rc=$?"
nm -u "$P/tests_ex15_x86.o" > "$P/undef_ex15_x86.txt"
aarch64-linux-gnu-gcc -std=gnu99 -O2 -Wall -Wextra -I research/qoi-next/exp15 -c research/qoi-next/exp15/tests_ex15.c -o "$P/tests_ex15_a64.o" > "$P/compile_tests_ex15_a64.log" 2>&1
echo "gnu99 aarch64 object rc=$?"
aarch64-linux-gnu-nm -u "$P/tests_ex15_a64.o" > "$P/undef_ex15_a64.txt"
echo "-- undefined x86-64 --"; cat "$P/undef_ex15_x86.txt"
echo "-- undefined aarch64 --"; cat "$P/undef_ex15_a64.txt"
if grep -q -E '__multi3|__udivti3|__divti3|__clzdi2|__ctzdi2|__popcountdi2|__multi' "$P/undef_ex15_x86.txt" "$P/undef_ex15_a64.txt"; then echo 'libgcc helper found in EX15 objects'; FAIL=1; else echo 'no libgcc helper in EX15 objects'; fi
aarch64-linux-gnu-gcc -std=gnu99 -O2 -static -Wall -Wextra -I research/qoi-next/exp15 research/qoi-next/exp15/tests_ex15.c -o "$P/tests_ex15_a64" > "$P/compile_tests_ex15_a64_bin.log" 2>&1
echo "aarch64 tests_ex15 static build rc=$?"
timeout 180 env QEMU_CPU=cortex-a76 "$P/tests_ex15_a64" > "$P/tests_ex15_a64.out" 2> "$P/tests_ex15_a64.err"
echo "QEMU tests_ex15 run rc=$?"
cat "$P/tests_ex15_a64.out"
aarch64-linux-gnu-gcc -std=gnu99 -O2 -static -Wall -Wextra -I research/qoi-next/exp15 research/qoi-next/exp15/real_check.c -o "$P/real_check_a64" > "$P/compile_real_check_a64.log" 2>&1
echo "aarch64 real_check static build rc=$?"
timeout 300 env QEMU_CPU=cortex-a76 "$P/real_check_a64" "$B/real_subset.tsv" > "$P/real_check_a64.out" 2> "$P/real_check_a64.err"
echo "QEMU real_check(3 items) run rc=$?"
cat "$P/real_check_a64.out"

mark '3. prototype strict C99 compile x86-64 + aarch64'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/proto_test.c" -o "$P/proto_test_x86" > "$P/compile_proto_x86.log" 2>&1
echo "x86-64 strict C99 rc=$? stderr_bytes=$(wc -c < "$P/compile_proto_x86.log")"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I "$E" "$E/proto_test.c" -o "$P/proto_test_a64" > "$P/compile_proto_a64.log" 2>&1
echo "aarch64 strict C99 rc=$? stderr_bytes=$(wc -c < "$P/compile_proto_a64.log")"
if [ -s "$P/compile_proto_x86.log" ] || [ -s "$P/compile_proto_a64.log" ]; then echo 'prototype compile produced diagnostics'; FAIL=1; fi

mark '4. prototype runs (native x86-64, QEMU aarch64, ASan/UBSan)'
"$P/proto_test_x86" > "$P/proto_test_x86.out" 2>&1; echo "x86-64 run rc=$?"; tail -n 3 "$P/proto_test_x86.out"
timeout 300 env QEMU_CPU=cortex-a76 "$P/proto_test_a64" > "$P/proto_test_a64.out" 2>&1; echo "QEMU aarch64 run rc=$?"; tail -n 3 "$P/proto_test_a64.out"
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/proto_test.c" -o "$P/proto_test_asan" > "$P/compile_proto_asan.log" 2>&1; echo "asan build rc=$?"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$P/proto_test_asan" > "$P/proto_test_asan.out" 2> "$P/proto_test_asan.err"; echo "asan/ubsan run rc=$?"; tail -n 1 "$P/proto_test_asan.out"; wc -c "$P/proto_test_asan.err"

mark '5. prototype probe object: undefined symbols + disassembly'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -c "$E/proto_probe.c" -o "$P/proto_probe_x86.o"; echo "x86 probe compile rc=$?"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -c "$E/proto_probe.c" -o "$P/proto_probe_a64.o"; echo "a64 probe compile rc=$?"
if [ ! -f "$P/proto_probe_x86.o" ] || [ ! -f "$P/proto_probe_a64.o" ]; then echo 'probe compile failed'; FAIL=1; fi
nm -u "$P/proto_probe_x86.o" > "$P/undef_probe_x86.txt"
aarch64-linux-gnu-nm -u "$P/proto_probe_a64.o" > "$P/undef_probe_a64.txt"
echo '-- undefined probe x86-64 --'; cat "$P/undef_probe_x86.txt"
echo '-- undefined probe aarch64 --'; cat "$P/undef_probe_a64.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -c "$E/proto_test.c" -o "$P/proto_test_x86.o"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -c "$E/proto_test.c" -o "$P/proto_test_a64.o"
nm -u "$P/proto_test_x86.o" > "$P/undef_test_x86.txt"
aarch64-linux-gnu-nm -u "$P/proto_test_a64.o" > "$P/undef_test_a64.txt"
echo '-- undefined proto_test x86-64 --'; cat "$P/undef_test_x86.txt"
echo '-- undefined proto_test aarch64 --'; cat "$P/undef_test_a64.txt"
if grep -q -E '__multi3|__udivti3|__divti3|__clzdi2|__ctzdi2|__popcountdi2|__multi|__addtf|__subtf' "$P/undef_test_x86.txt" "$P/undef_test_a64.txt" "$P/undef_probe_x86.txt" "$P/undef_probe_a64.txt"; then echo 'libgcc helper found in prototype objects'; FAIL=1; else echo 'no libgcc helper in prototype objects'; fi
for fn in probe_rd64 probe_rd64_off1 probe_wr64 probe_wr64_off1 probe_pack8 probe_unpack8 probe_line8 probe_put16 probe_get16 probe_bsub8 probe_width; do
  objdump -d --no-show-raw-insn --disassemble="$fn" "$P/proto_probe_x86.o" > "$P/disasm_x86_$fn.txt" 2>&1
  aarch64-linux-gnu-objdump -d --no-show-raw-insn --disassemble="$fn" "$P/proto_probe_a64.o" > "$P/disasm_a64_$fn.txt" 2>&1
done
for fn in proto_enc_block proto_dec_block.part.0 proto_decode.part.0; do
  objdump -d --no-show-raw-insn --disassemble="$fn" "$P/proto_test_x86.o" > "$P/disasm_x86_$fn.txt" 2>&1
  aarch64-linux-gnu-objdump -d --no-show-raw-insn --disassemble="$fn" "$P/proto_test_a64.o" > "$P/disasm_a64_$fn.txt" 2>&1
done
echo '-- x86-64 probe_rd64_off1 --'; cat "$P/disasm_x86_probe_rd64_off1.txt"
echo '-- aarch64 probe_rd64_off1 --'; cat "$P/disasm_a64_probe_rd64_off1.txt"
echo '-- x86-64 probe_wr64_off1 --'; cat "$P/disasm_x86_probe_wr64_off1.txt"
echo '-- aarch64 probe_wr64_off1 --'; cat "$P/disasm_a64_probe_wr64_off1.txt"
echo '-- x86-64 probe_line8 --'; cat "$P/disasm_x86_probe_line8.txt"
echo '-- aarch64 probe_line8 --'; cat "$P/disasm_a64_probe_line8.txt"
echo '-- call/branch audit in probe functions --'
for arch in x86 a64; do
  for fn in probe_rd64 probe_rd64_off1 probe_wr64 probe_wr64_off1 probe_pack8 probe_unpack8 probe_line8 probe_put16 probe_get16 probe_bsub8 probe_width proto_enc_block proto_dec_block.part.0; do
    if grep -q -E '\bcall\b|\bbl\b' "$P/disasm_${arch}_${fn}.txt"; then echo "$arch $fn: CALL/BL found"; fi
  done
done
echo '-- proto_decode calls (expected libc malloc/memcpy/memset/free) --'
grep -E '\bcall\b|\bbl\b' "$P/disasm_x86_proto_decode.part.0.txt" | head -n 12 || true
grep -E '\bbl\b' "$P/disasm_a64_proto_decode.part.0.txt" | head -n 12 || true
echo '-- multiply/shift instructions used --'
grep -E 'imul|mul|shl|shr|and|or|xor' "$P/disasm_x86_probe_line8.txt" | head -n 12
grep -E '\bmul\b|lsl|lsr|and|orr|eor' "$P/disasm_a64_probe_line8.txt" | head -n 12
echo '-- table symbols --'
nm -S "$P/proto_probe_x86.o" | grep -E 'proto_bl4|proto_cbias' || true
aarch64-linux-gnu-nm -S "$P/proto_probe_a64.o" | grep -E 'proto_bl4|proto_cbias' || true
readelf -s "$P/proto_probe_x86.o" | grep -E 'proto_bl4|proto_cbias' || true

mark '6. line counts (c99ref15 strip_comments rule)'
python3 -B "$E/count_lines.py" --functions research/qoi-next/exp15/ex15.h research/qoi-next/c99ref15/qoi_next.h "$E/ex16_port_proto.h" "$E/proto_probe.c" "$E/proto_test.c" > "$P/lines.txt"
cat "$P/lines.txt"

mark '7. summary'
echo "RESULT: $( [ "$FAIL" -eq 0 ] && echo PASS || echo FAIL )"
exit "$FAIL"
