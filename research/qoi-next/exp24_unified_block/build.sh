#!/bin/bash
# exp24_unified_block build: strict C99 compiles (x86-64/aarch64), synthetic tests
# (O2/San/QEMU), 449-item RGB24/RGBA32 roundtrip K1 + K0, SIMD block-identity rerun,
# 420/422 full byte-identity digests, compression analysis, line counts and short-screening
# benchmarks. Heavy stages: EXP24_SKIP_REAL=1 skips 449-item runs; EXP24_SKIP_BENCH=1 skips
# perf runs; EXP24_FULL=1 runs the 4x449 420/422 byte digests (~10 GB output encoded twice).
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp24_unified_block
B=bin/qoi-next-research/build-exp24
CORE=research/qoi-next/release22/core
FROZEN=research/qoi-next/release22/ext_yuv
P=research/qoi-next/perf14
REFY=research/qoi-next/c99ref21_yuv
mkdir -p "$B/logs" "$B/plugins" "$E/results/logs"
LOG="$B/logs/build.log"; : > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "exp24-unified build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "aarch64-gcc: $(aarch64-linux-gnu-gcc --version | head -1)"
echo "loadavg: $(cat /proc/loadavg)"
echo '[subsets]'
python3 -B "$E/make_subsets.py" > "$B/logs/make_subsets.log"
echo '[strict x86 compiles]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/tests_exp24.c" -o "$B/tests_exp24" 2> "$E/results/logs/strict_tests_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DQN_RGB_K1=0 -I "$E" "$E/tests_exp24.c" -o "$B/tests_exp24_k0" 2> "$E/results/logs/strict_tests_k0_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DQN_RGB_UP=0 -I "$E" "$E/tests_exp24.c" -o "$B/tests_exp24_u2" 2> "$E/results/logs/strict_tests_u2_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/real_check_exp24.c" -o "$B/real_check_k1" 2> "$E/results/logs/strict_real_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DQN_RGB_K1=0 -I "$E" "$E/real_check_exp24.c" -o "$B/real_check_k0" 2> "$E/results/logs/strict_real_k0_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$E" -I "$P/plugins" -DQY_NAME='"exp24_k1"' "$E/exp24_plugin.c" -o "$B/plugins/exp24_k1.so" 2> "$E/results/logs/strict_plugin_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -DQN_RGB_K1=0 -I "$E" -I "$P/plugins" -DQY_NAME='"exp24_k0"' "$E/exp24_plugin.c" -o "$B/plugins/exp24_k0.so" 2> "$E/results/logs/strict_plugin_k0_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$E" -I "$P/plugins" -DQY_NAME='"exp24yuv"' "$E/exp24_yuv_plugin.c" -o "$B/plugins/exp24yuv.so" 2> "$E/results/logs/strict_yuv_plugin_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$FROZEN" -I "$P/plugins" -DQY_NAME='"ref21yuv"' "$REFY/c99ref21_plugin.c" -o "$B/plugins/ref21yuv.so" 2> "$E/results/logs/strict_ref21_plugin.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$P/plugins" -I "$CORE" -DP14_NAME='"qpu21"' research/qoi-next/c99ref21_core/qpu_plugin.c -o "$B/plugins/qpu21.so" 2> "$E/results/logs/strict_qpu21_plugin.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$P/plugins" -I third_party "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so" 2> "$E/results/logs/strict_qoi_c_plugin.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$REFY" "$E/enc_digest.c" -o "$B/enc_digest_ref" 2> "$E/results/logs/strict_digest_ref_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DUSE_EXP -I "$E" "$E/enc_digest.c" -o "$B/enc_digest_exp" 2> "$E/results/logs/strict_digest_exp_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$FROZEN" "$E/old_reject.c" -o "$B/old_reject" 2> "$E/results/logs/strict_old_reject_x86.txt"
echo '[strict aarch64 compiles]'
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I "$E" "$E/tests_exp24.c" -o "$B/tests_exp24_aarch64" 2> "$E/results/logs/strict_tests_aarch64.txt"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I "$E" "$E/real_check_exp24.c" -o "$B/real_check_exp24_aarch64" 2> "$E/results/logs/strict_real_aarch64.txt"
echo '[synthetic tests O2: K1/K0/LEFT-only]'
"$B/tests_exp24" | tee "$E/results/tests_o2.txt"
"$B/tests_exp24_k0" | tee "$E/results/tests_k0_o2.txt"
"$B/tests_exp24_u2" | tee "$E/results/tests_u2_o2.txt"
echo '[sanitizers]'
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/tests_exp24.c" -o "$B/tests_exp24_san"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/tests_exp24_san" > "$E/results/tests_san.txt" 2>&1
tail -1 "$E/results/tests_san.txt"
echo '[aarch64 QEMU synthetic]'
env QEMU_CPU=cortex-a76 timeout 300 "$B/tests_exp24_aarch64" > "$E/results/tests_aarch64_qemu.txt" 2>&1
tail -1 "$E/results/tests_aarch64_qemu.txt"
if [ "${EXP24_SKIP_REAL:-0}" != "1" ]; then
    echo '[449-item real check K1]'
    t0=$(date +%s)
    "$B/real_check_k1" bin/data/manifest.csv "$E/results/real_k1.csv" 1 > "$E/results/real_k1.txt" 2> "$B/real_k1.err"
    echo "K1 elapsed=$(( $(date +%s) - t0 ))s"; tail -3 "$E/results/real_k1.txt"
    echo '[K0 real check]'
    t0=$(date +%s)
    "$B/real_check_k0" bin/data/manifest.csv "$E/results/real_k0.csv" 1 > "$E/results/real_k0.txt" 2> "$B/real_k0.err"
    echo "K0 elapsed=$(( $(date +%s) - t0 ))s"; tail -3 "$E/results/real_k0.txt"
    echo '[san sample]'
    gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/real_check_exp24.c" -o "$B/real_check_san"
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/real_check_san" "$B/san_sample.csv" "$E/results/real_san.csv" 1 > "$E/results/real_san.txt" 2>&1
    tail -3 "$E/results/real_san.txt"
    echo '[aarch64 QEMU sample]'
    env QEMU_CPU=cortex-a76 timeout 600 "$B/real_check_exp24_aarch64" "$B/qemu_sample.csv" "$E/results/real_aarch64_qemu.csv" 1 > "$E/results/real_aarch64_qemu.txt" 2>&1
    tail -3 "$E/results/real_aarch64_qemu.txt"
fi
echo '[simd17 60,612-block AVX2/NEON rerun]'
if [ -x bin/qoi-next-research/build-simd17/test_equiv_avx2 ]; then
    bin/qoi-next-research/build-simd17/test_equiv_avx2 > "$E/results/simd17_equiv_avx2.txt" 2>&1; tail -1 "$E/results/simd17_equiv_avx2.txt"
    env QEMU_CPU=cortex-a76 timeout 300 bin/qoi-next-research/build-simd17/test_equiv_neon > "$E/results/simd17_equiv_neon_qemu.txt" 2>&1; tail -1 "$E/results/simd17_equiv_neon_qemu.txt"
fi
echo '[block identity + old decoder rejection]'
python3 -B "$E/block_hash.py" | tee "$E/results/block_code_identity.txt"
"$B/old_reject" > "$E/results/old_reject.txt"; tail -1 "$E/results/old_reject.txt"
echo '[line counts]'
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_unified_block_exp.h" > "$E/results/line_count_exp24.txt" || true
grep 'counted lines' "$E/results/line_count_exp24.txt"
python3 -B "$E/line_variants.py" | tee "$E/results/line_count_variants.txt"
if [ "${EXP24_FULL:-0}" = "1" ]; then
    echo '[420/422 byte-identity digests: frozen QNC4 vs exp24 over 449 items x 4 layouts]'
    for lay in i420 yuva420p i422 yuva422p; do
        "$B/enc_digest_ref" "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests/$lay.tsv" > "$E/results/side_${lay}_ref.txt" 2>&1
        "$B/enc_digest_exp" "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests/$lay.tsv" > "$E/results/side_${lay}_exp.txt" 2>&1
        diff "$E/results/side_${lay}_ref.txt" "$E/results/side_${lay}_exp.txt" && echo "$lay IDENTICAL"
    done
else echo 'side digests skipped (EXP24_FULL=1 to rerun; existing results/ are delivered)'; fi
if [ -f "$E/results/real_k1.csv" ] && [ -f "$E/results/real_k0.csv" ]; then
    echo '[compression summary]'
    python3 -B "$E/analyze_compression.py" | tee "$E/results/compression_summary.txt"
fi
echo '[perf driver build + short screening]'
g++ -O2 -std=c++14 -Wall -Wextra -I "$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver" 2> "$E/results/logs/strict_perf_driver.txt" || true
if [ "${EXP24_SKIP_BENCH:-0}" != "1" ] && [ -x "$B/perf_driver" ]; then
    python3 -B "$E/bench_rgb_compare.py" | tee "$E/results/timing_rgb_compare.txt"
    python3 -B "$E/bench420_side.py" | tee "$E/results/timing_420_side_effect.txt"
fi
echo '[done]'