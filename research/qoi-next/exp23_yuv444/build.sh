#!/bin/bash
# exp23_yuv444 build: strict compiles, synthetic tests (O2/San/aarch64 QEMU), 449-item
# derived 4:4:4 real check, SIMD block equivalence rerun, 420 side-effect digests, RGB ablation,
# and short-screening benchmarks. Heavy stages can be skipped with EXP23_SKIP_*; side digests
# run only when EXP23_FULL=1 (they encode ~10 GB of derived 420/422 streams twice).
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp23_yuv444
B=bin/qoi-next-research/build-exp23-yuv444
CORE=research/qoi-next/release22/core
FROZEN=research/qoi-next/release22/ext_yuv
P=research/qoi-next/perf14
REFY=research/qoi-next/c99ref21_yuv
mkdir -p "$B/logs" "$B/plugins" "$E/results/logs"
LOG="$B/logs/build.log"; : > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "exp23-yuv444 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "aarch64-gcc: $(aarch64-linux-gnu-gcc --version | head -1)"
echo "loadavg: $(cat /proc/loadavg)"
echo '[subsets]'
python3 -B "$E/make_subsets.py" > "$B/logs/make_subsets.log"
echo '[strict x86 compiles]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/tests_exp23.c" -o "$B/tests_exp23" 2> "$E/results/logs/strict_tests_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -I "$CORE" "$E/real_check_exp23.c" -o "$B/real_check_exp23" 2> "$E/results/logs/strict_real_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" -I "$CORE" "$E/bench_exp23.c" -llz4 -o "$B/bench_exp23" 2> "$E/results/logs/strict_bench_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$E" -I "$P/plugins" -DQY_NAME='"exp23yuv"' "$E/exp23_plugin.c" -o "$B/plugins/exp23yuv.so" 2> "$E/results/logs/strict_plugin_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$REFY" "$E/enc_digest.c" -o "$B/enc_digest_ref" 2> "$E/results/logs/strict_digest_ref_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -DUSE_EXP -I "$E" "$E/enc_digest.c" -o "$B/enc_digest_exp" 2> "$E/results/logs/strict_digest_exp_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$FROZEN" "$E/old_reject.c" -o "$B/old_reject" 2> "$E/results/logs/strict_old_reject_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$CORE" "$E/rgb_ablation_check.c" -o "$B/rgb_ablation_ref" 2> "$E/results/logs/strict_rgb_ablation_ref_x86.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E/qp_rgb_ablation" "$E/rgb_ablation_check.c" -o "$B/rgb_ablation_exp" 2> "$E/results/logs/strict_rgb_ablation_exp_x86.txt"
echo '[strict aarch64 compiles]'
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I "$E" "$E/tests_exp23.c" -o "$B/tests_exp23_aarch64" 2> "$E/results/logs/strict_tests_aarch64.txt"
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -DEXP23_NO_QP -I "$E" "$E/real_check_exp23.c" -o "$B/real_check_exp23_aarch64" 2> "$E/results/logs/strict_real_aarch64.txt"
echo '[synthetic tests O2/San/QEMU]'
"$B/tests_exp23" | tee "$E/results/tests_o2.txt"
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/tests_exp23.c" -o "$B/tests_exp23_san"
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/tests_exp23_san" > "$E/results/tests_san.txt" 2>&1
tail -1 "$E/results/tests_san.txt"
env QEMU_CPU=cortex-a76 timeout 300 "$B/tests_exp23_aarch64" > "$E/results/tests_aarch64_qemu.txt" 2>&1
tail -1 "$E/results/tests_aarch64_qemu.txt"
if [ "${EXP23_SKIP_REAL:-0}" != "1" ]; then
    echo '[449-item derived real check O2]'
    "$B/real_check_exp23" bin/data/manifest.csv "$E/results/real_o2_444.csv" "$REFY/results/monotonic.csv" 1 > "$E/results/real_o2_444.txt" 2>&1
    grep -E '^(SUMMARY|BYTES|BPP|WINS)' "$E/results/real_o2_444.txt"
    echo '[San sample]'
    gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Werror -DEXP23_NO_QP -I "$E" "$E/real_check_exp23.c" -o "$B/real_check_exp23_san"
    ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 "$B/real_check_exp23_san" "$B/san_sample.csv" "$E/results/real_san_444.csv" - 1 > "$E/results/real_san_444.txt" 2>&1
    tail -1 "$E/results/real_san_444.txt"
    echo '[aarch64 QEMU sample]'
    env QEMU_CPU=cortex-a76 timeout 600 "$B/real_check_exp23_aarch64" "$B/qemu_sample.csv" "$E/results/real_aarch64_qemu_444.csv" - 1 > "$E/results/real_aarch64_qemu_444.txt" 2>&1
    tail -1 "$E/results/real_aarch64_qemu_444.txt"
fi
echo '[simd17 60,612-block AVX2/NEON rerun]'
if [ -x bin/qoi-next-research/build-simd17/test_equiv_avx2 ]; then
    bin/qoi-next-research/build-simd17/test_equiv_avx2 > "$E/results/simd17_equiv_avx2.txt" 2>&1; tail -1 "$E/results/simd17_equiv_avx2.txt"
    env QEMU_CPU=cortex-a76 timeout 300 bin/qoi-next-research/build-simd17/test_equiv_neon > "$E/results/simd17_equiv_neon_qemu.txt" 2>&1; tail -1 "$E/results/simd17_equiv_neon_qemu.txt"
fi
python3 -B "$E/block_hash.py" | tee "$E/results/block_code_identity.txt"
echo '[line counts]'
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_yuv444_exp.h" > "$E/results/line_count_exp23.txt" || true
grep 'counted lines' "$E/results/line_count_exp23.txt"
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qp_rgb_ablation/qoi_unified.h" > "$E/results/line_count_qp_ablation_unified.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qp_rgb_ablation/qoi_unified_core.h" > "$E/results/line_count_qp_ablation_core.txt" || true
grep 'counted lines' "$E/results/line_count_qp_ablation_unified.txt"
grep 'counted lines' "$E/results/line_count_qp_ablation_core.txt"
python3 -B "$E/line_variants.py" | tee "$E/results/line_count_variants.txt"
echo '[256-item RGB ablation byte equivalence]'
M=research/qoi-next/perf14/manifests
SET="$M/rgb_full59.tsv $M/rgb_strat.tsv $M/rgba_full148.tsv $M/rgba_strat.tsv $M/bear_rgba.tsv $M/new4_rgba.tsv"
"$B/rgb_ablation_ref" $SET > "$E/results/rgb_ablation_ref.txt" 2>&1
"$B/rgb_ablation_exp" $SET > "$E/results/rgb_ablation_ablation.txt" 2>&1
diff "$E/results/rgb_ablation_ref.txt" "$E/results/rgb_ablation_ablation.txt" && echo RGB256_IDENTICAL
tail -1 "$E/results/rgb_ablation_ref.txt"
echo '[old decoder rejects 444 flags]'
"$B/old_reject" | tee "$E/results/old_reject.txt"
echo '[compression summary]'
if [ -f "$E/results/real_o2_444.csv" ]; then python3 -B "$E/analyze_compression.py" | tee "$E/results/compression_summary.txt"; fi
if [ "${EXP23_FULL:-0}" = "1" ]; then
    echo '[420/422 byte-identity digests: frozen vs exp23 over 449 items x 4 layouts]'
    for lay in i420 yuva420p i422 yuva422p; do
        "$B/enc_digest_ref" "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests/$lay.tsv" > "$E/results/side_${lay}_ref.txt" 2>&1
        "$B/enc_digest_exp" "bin/qoi-next-research/build-c99ref21-yuv/derived/manifests/$lay.tsv" > "$E/results/side_${lay}_exp.txt" 2>&1
        diff "$E/results/side_${lay}_ref.txt" "$E/results/side_${lay}_exp.txt" && echo "$lay IDENTICAL"
    done
else echo 'side digests skipped (EXP23_FULL=1 to rerun; existing results/ are delivered)'; fi
echo '[plugins + perf driver for 420/RGB side screening]'
g++ -O2 -std=c++14 -Wall -Wextra -I "$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver" 2> "$E/results/logs/strict_perf_driver.txt" || true
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$FROZEN" -I "$P/plugins" -DQY_NAME='"ref21yuv"' "$REFY/c99ref21_plugin.c" -o "$B/plugins/ref21yuv.so" 2> "$E/results/logs/strict_ref21_plugin.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$P/plugins" -I "$CORE" -DP14_NAME='"qpu21"' research/qoi-next/c99ref21_core/qpu_plugin.c -o "$B/plugins/qpu21.so" 2> "$E/results/logs/strict_qpu21_plugin.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I "$P/plugins" -I "$E/qp_rgb_ablation" -DP14_NAME='"qpu_ablate"' research/qoi-next/c99ref21_core/qpu_plugin.c -o "$B/plugins/qpu_ablate.so" 2> "$E/results/logs/strict_qpu_ablate_plugin.txt"
if [ "${EXP23_SKIP_BENCH:-0}" != "1" ] && [ -x "$B/bench_exp23" ]; then
    echo '[102-item 4:4:4 short screening: CPU9, 3x80ms]'
    "$B/bench_exp23" "$B/subset_102.csv" "$E/results/bench_102.json" 3 80 20 9 | tee "$E/results/bench_102.txt"
    if [ -x "$B/perf_driver" ]; then
        echo '[420 side-effect perf screening]'
        python3 -B "$E/bench420_compare.py" | tee "$E/results/timing_420_side_effect.txt"
        echo '[RGB ablation perf screening]'
        python3 -B "$E/bench_rgb_ablation.py" | tee "$E/results/timing_rgb_ablation.txt"
    fi
fi
echo '[done]'
