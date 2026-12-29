#!/bin/bash
# Build + verify + short-screening benchmark for simd17 (non-final timing).
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
S=research/qoi-next/simd17
B=bin/qoi-next-research/build-simd17
REF=research/qoi-next/c99ref16
mkdir -p "$B/logs" "$B/obj" "$S/results"
LOG="$B/logs/build.log"; : > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "simd17 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "aarch64-gcc: $(aarch64-linux-gnu-gcc --version | head -1)"
echo "loadavg before: $(cat /proc/loadavg)"

echo '[1] x86-64 strict compile: scalar + AVX2 kernels'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -mno-avx -mno-avx2 -I"$S/kernels" -c "$S/kernels/qn_kernel_scalar.c" -o "$B/obj/qn_kernel_scalar.o" 2> "$S/results/compile_scalar_x86.log"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -mavx2 -I"$S/kernels" -c "$S/kernels/qn_kernel_avx2.c" -o "$B/obj/qn_kernel_avx2.o" 2> "$S/results/compile_avx2.log"
echo "scalar warnings bytes=$(wc -c < "$S/results/compile_scalar_x86.log") avx2 warnings bytes=$(wc -c < "$S/results/compile_avx2.log")"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DQN_TEST_AVX2 -I"$S/kernels" -I"$REF" "$S/tests/test_equiv.c" "$B/obj/qn_kernel_scalar.o" "$B/obj/qn_kernel_avx2.o" -o "$B/test_equiv_avx2" 2> "$S/results/compile_test_equiv_x86.log"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$S/kernels" "$S/tests/bench_kernel.c" "$B/obj/qn_kernel_scalar.o" "$B/obj/qn_kernel_avx2.o" -o "$B/bench_kernel" 2> "$S/results/compile_bench_x86.log"
echo "test_equiv/bench warnings bytes=$(wc -c < "$S/results/compile_test_equiv_x86.log")/$(wc -c < "$S/results/compile_bench_x86.log")"

echo '[2] x86-64 equivalence test (scalar+AVX2 vs c99ref16 oracle + HALF_FIXED oracle)'
"$B/test_equiv_avx2" | tee "$S/results/test_equiv_avx2.txt"

echo "[3] AVX2 short-screening benchmark (NON-FINAL) pinned to CPU13"
echo "loadavg before bench: $(cat /proc/loadavg)" | tee "$S/results/bench_avx2_cpu13.txt"
taskset -c 13 "$B/bench_kernel" | tee -a "$S/results/bench_avx2_cpu13.txt"
echo "loadavg after bench: $(cat /proc/loadavg)" | tee -a "$S/results/bench_avx2_cpu13.txt"

echo '[4] x86-64 disassembly + loop instruction audit'
objdump -d -M intel "$B/bench_kernel" > "$B/obj/bench_kernel_disasm.txt"
python3 -B "$S/tools/disasm_audit.py" x86 "$B/obj/bench_kernel_disasm.txt" "$S/results/avx2_loop_instr.txt"

echo '[5] aarch64 strict cross compile (zero warnings required)'
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$S/kernels" -c "$S/kernels/qn_kernel_scalar.c" -o "$B/obj/qn_kernel_scalar_a64.o" 2> "$S/results/neon_compile_scalar.log"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$S/kernels" -c "$S/kernels/qn_kernel_neon.c" -o "$B/obj/qn_kernel_neon.o" 2> "$S/results/neon_compile.log"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$S/kernels" -I"$REF" "$S/tests/test_equiv.c" "$B/obj/qn_kernel_scalar_a64.o" "$B/obj/qn_kernel_neon.o" -static -o "$B/test_equiv_neon" 2> "$S/results/neon_compile_test.log"
echo "aarch64 warnings bytes: scalar=$(wc -c < "$S/results/neon_compile_scalar.log") neon=$(wc -c < "$S/results/neon_compile.log") test=$(wc -c < "$S/results/neon_compile_test.log")"

echo '[6] aarch64 NEON functional cross-check under QEMU (binfmt, no timing)'
env QEMU_CPU=cortex-a76 timeout 300 "$B/test_equiv_neon" | tee "$S/results/test_equiv_neon_qemu.txt"

echo '[7] aarch64 disassembly audit (real NEON instructions)'
aarch64-linux-gnu-objdump -d "$B/test_equiv_neon" > "$B/obj/test_equiv_neon_disasm.txt"
python3 -B "$S/tools/disasm_audit.py" neon "$B/obj/test_equiv_neon_disasm.txt" "$S/results/neon_disasm_summary.txt"

echo '[8] CUDA/SIMT byte ablation (14 manifests, 762 items; ~2-3 min; set QN_SKIP_ABLATION=1 to skip)'
if [ "${QN_SKIP_ABLATION:-0}" != "1" ]; then
    bash "$S/ablation/run_ablation.sh" | tee "$S/results/ablation_stdout.txt"
fi
echo '[build+test complete]'
