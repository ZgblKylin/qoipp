#!/bin/bash
# exp19-yuv build (WSL x86-64, scalar, no -march=native). Run from anywhere.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp19_yuv
E18=research/qoi-next/exp18_yuv
B=bin/qoi-next-research/build-exp19-yuv
P=research/qoi-next/perf14
R=research/qoi-next/c99ref16
mkdir -p "$B/plugins" "$B/logs" "$E/results"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "exp19-yuv build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
echo '[line count]'
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_yuv.h" | tee "$E/results/line_count_core.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_yuv_api.h" | tee "$E/results/line_count_api.txt" || true
echo '[perf driver]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
echo '[upstream plugins]'
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
echo '[ref16 plugin]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$R" -I"$P/plugins" -DQNC3_NAME='"ref16"' "$R/qnc3_plugin.c" -o "$B/plugins/ref16.so"
echo '[exp18 cross decoder plugin (read-only source)]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E18" -I"$P/plugins" -DQY_NAME='"exp18yuv"' "$E18/exp18_plugin.c" -o "$B/plugins/exp18yuv.so"
echo '[exp19 yuv plugin]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E" -I"$P/plugins" -DQY_NAME='"exp19yuv"' "$E/exp19_plugin.c" -o "$B/plugins/exp19yuv.so"
echo '[tests]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_exp19_yuv.c" -o "$B/tests_exp19_yuv"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/real_check.c" -o "$B/real_check"
"$B/tests_exp19_yuv" | tee "$E/results/tests_o2.txt"
echo '[strict compile transcript x86]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -I"$P/plugins" -fPIC -shared "$E/exp19_plugin.c" -o /dev/null > "$B/logs/strict_compile_x86.txt" 2>&1
cat "$B/logs/strict_compile_x86.txt"
echo '[hashes]'
sha256sum "$E/qoi_yuv.h" "$E/qoi_yuv_api.h" "$E/exp19_plugin.c" "$E/tests_exp19_yuv.c" "$E/real_check.c" "$B/plugins/exp19yuv.so" "$B/plugins/exp18yuv.so" "$B/perf_driver" > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"
echo '[build complete]'
