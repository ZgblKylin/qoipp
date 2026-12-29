#!/bin/bash
set -uo pipefail
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
B=bin/qoi-next-research/build-verify16; E=research/qoi-next/exp16_port; V=research/qoi-next/round16-verify
echo '== port recompute =='
python3 -B "$V/recompute_port.py" 2>&1 | tee "$V/recompute_port.txt"
echo '== forbidden tokens in port header/proto =='
grep -nE '__int128|__builtin|typeof' "$E/ex16_port_proto.h" "$E/crc_kernels.h" "$E/proto_test.c" || echo none
echo '== strict C99 x86-64 proto_test =='
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/proto_test.c" -o "$B/proto_test_x86" 2> "$B/logs/proto_x86_compile.txt"; echo "x86_exit=$? stderr_bytes=$(wc -c < $B/logs/proto_x86_compile.txt)"
"$B/proto_test_x86" | tail -3
echo '== strict C99 aarch64 static proto_test + QEMU =='
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I "$E" "$E/proto_test.c" -o "$B/proto_test_a64" 2> "$B/logs/proto_a64_compile.txt"; echo "a64_exit=$? stderr_bytes=$(wc -c < $B/logs/proto_a64_compile.txt)"
timeout 300 "$B/proto_test_a64" > "$V/proto_test_a64_qemu.txt" 2>&1; echo "qemu_exit=$?" | tee -a "$V/proto_test_a64_qemu.txt"
tail -4 "$V/proto_test_a64_qemu.txt"
echo '== hashes =='
sha256sum "$E/results/crc_ablation_summary.json" "$E/results/timing_crc.json" "$E/results/crc_stream_equivalence.json" "$E/results/crc_detection.txt" "$E/results/portability.log" "$E/results/qemu_version.txt" "$E/ex16_port_proto.h" "$E/proto_test.c"