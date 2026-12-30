#!/bin/bash
# c99ref21_yuv build: strict compiles, tests, benchmark/verifier tools and plugins.
# Run from anywhere (WSL). Heavy dataset derivation is in derive_422.py; checks in check.sh.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/c99ref21_yuv
B=bin/qoi-next-research/build-c99ref21-yuv
P=research/qoi-next/perf14
E19=research/qoi-next/exp19_yuv
R=research/qoi-next/c99ref16
U=research/qoi-next/exp20_unified
mkdir -p "$B/logs" "$B/plugins" "$E/results/logs"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "c99ref21-yuv build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "aarch64-gcc: $(aarch64-linux-gnu-gcc --version | head -1)"
echo '[line count]'
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_yuv.h" | tee "$E/results/line_count_header.txt" || true
echo '[core tools strict x86]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/derive422.c" -o "$B/derive422"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_c99ref21_yuv.c" -o "$B/tests_c99ref21_yuv"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/real_check.c" -o "$B/real_check"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/bench_yuv.c" -llz4 -o "$B/bench_yuv"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$U" "$E/monotonic444.c" -o "$B/monotonic444"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -fPIC -shared "$E/c99ref21_plugin.c" -o "$B/plugins/ref21yuv.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -I"$E19" -fPIC -shared "$E/xdec_qnc3.c" -o "$B/plugins/xdec_qnc3.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -fPIC -shared "$E/xdec_qnc4.c" -o "$B/plugins/xdec_qnc4.so"
echo '[strict compile transcripts x86]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/tests_c99ref21_yuv.c" -o /dev/null > "$E/results/logs/strict_compile_x86_tests.txt" 2>&1
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/real_check.c" -o /dev/null > "$E/results/logs/strict_compile_x86_real.txt" 2>&1
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -fPIC -c "$E/c99ref21_plugin.c" -o /dev/null > "$E/results/logs/strict_compile_x86_plugin.txt" 2>&1
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -I"$E19" -fPIC -c "$E/xdec_qnc3.c" -o /dev/null > "$E/results/logs/strict_compile_x86_xdec_qnc3.txt" 2>&1
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -fPIC -c "$E/xdec_qnc4.c" -o /dev/null > "$E/results/logs/strict_compile_x86_xdec_qnc4.txt" 2>&1
echo '[tests O2]'
"$B/tests_c99ref21_yuv" | tee "$E/results/tests_o2.txt"
echo '[perf driver + reference plugins]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E19" -I"$P/plugins" -DQY_NAME='"exp19yuv"' "$E19/exp19_plugin.c" -o "$B/plugins/exp19yuv.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$R" -I"$P/plugins" -DQNC3_NAME='"ref16"' "$R/qnc3_plugin.c" -o "$B/plugins/ref16.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -I"$P/plugins" "$P/plugins/perf_lz4_plugin.c" -llz4 -o "$B/plugins/lz4_fast.so"
echo '[aarch64 strict compile]'
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$E/tests_c99ref21_yuv.c" -o "$B/tests_c99ref21_yuv_aarch64" > "$E/results/logs/strict_compile_aarch64_tests.txt" 2>&1
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -static -I"$E" "$E/real_check.c" -o "$B/real_check_aarch64" > "$E/results/logs/strict_compile_aarch64_real.txt" 2>&1
aarch64-linux-gnu-gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -I"$E" -I"$P/plugins" -c "$E/c99ref21_plugin.c" -o "$B/logs/ref21_aarch64.o" > "$E/results/logs/strict_compile_aarch64_plugin.txt" 2>&1
echo '[build complete]'
