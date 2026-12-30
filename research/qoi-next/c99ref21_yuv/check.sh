#!/bin/bash
# c99ref21_yuv correctness reproduction: O2/san tests, derived 422 full loopback + sample,
# QEMU aarch64, simd17 block equivalence, 420 byte/cross verification, 422 timing.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/c99ref21_yuv
B=bin/qoi-next-research/build-c99ref21-yuv
M=research/qoi-next/perf14/manifests
SAN='-std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror'
mkdir -p "$B/logs" "$E/results/logs"
if [ ! -f "$B/derived/manifests/i422.tsv" ]; then
    python3 -B "$E/derive_422.py"
fi
echo '[tests O2/San]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_c99ref21_yuv.c" -o "$B/tests_c99ref21_yuv"
"$B/tests_c99ref21_yuv" > "$E/results/tests_o2.txt" 2>&1
gcc $SAN -I"$E" "$E/tests_c99ref21_yuv.c" -o "$B/tests_san"
gcc $SAN -I"$E" "$E/real_check.c" -o "$B/real_check_san"
export ASAN_OPTIONS=detect_leaks=1:halt_on_error=1
export UBSAN_OPTIONS=halt_on_error=1
"$B/tests_san" > "$E/results/tests_san.txt" 2>&1
"$B/real_check_san" "$E/results/san_422_sample.tsv" > "$E/results/real_san_422.txt" 2>&1
echo '[422 full loopback O2]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/real_check.c" -o "$B/real_check"
"$B/real_check" "$B/derived/manifests/i422.tsv" "$B/derived/manifests/yuva422p.tsv" > "$E/results/real_o2_422.txt" 2>&1
echo '[aarch64 QEMU]'
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$E/tests_c99ref21_yuv.c" -o "$B/tests_c99ref21_yuv_aarch64"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$E/real_check.c" -o "$B/real_check_aarch64"
"$B/tests_c99ref21_yuv_aarch64" > "$E/results/tests_aarch64_qemu.txt" 2>&1
"$B/real_check_aarch64" "$E/results/qemu_422_sample.tsv" > "$E/results/real_aarch64_qemu_422.txt" 2>&1
echo '[simd17 rerun]'
if [ -x "$ROOT/bin/qoi-next-research/build-simd17/test_equiv_avx2" ]; then
    "$ROOT/bin/qoi-next-research/build-simd17/test_equiv_avx2" > "$E/results/simd17_equiv_avx2.txt" 2>&1
    "$ROOT/bin/qoi-next-research/build-simd17/test_equiv_neon" > "$E/results/simd17_equiv_neon_qemu.txt" 2>&1
fi
echo '[420 verify]'
python3 -B "$E/verify_420.py" > "$E/results/verify_420_stdout.txt" 2>&1
echo '[422 monotonic + timing]'
"$B/monotonic444" "$B/derive_tasks.tsv" "$E/results/monotonic.csv" > "$E/results/monotonic_stdout.txt" 2>&1
python3 -B "$E/bench.py" 422 3 80 20 > "$E/results/timing_422_stdout.txt" 2>&1
python3 -B "$E/bench.py" i420_strat 3 80 20 > "$E/results/timing_i420_stdout.txt" 2>&1
python3 -B "$E/bench.py" yuva_strat 3 80 20 > "$E/results/timing_yuva_stdout.txt" 2>&1
echo ALL_DONE
