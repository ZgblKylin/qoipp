#!/bin/bash
# EX16 YUV experiment build (WSL x86-64, scalar, no -march=native). Run from anywhere.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-yuv
P=research/qoi-next/perf14
E=research/qoi-next/exp16_yuv
mkdir -p "$B/plugins" "$B/logs"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "EX16 YUV build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "ROOT=$ROOT"

echo '[perf driver]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"

echo '[upstream qoy_e2e plugin]'
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 \
    "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"

CF='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared'
build_plugin() {
    local label="$1"; shift
    gcc $CF -I "$E" -I "$P/plugins" -DEX16_NAME="\"$label\"" "$@" "$E/ex16_plugin.c" -o "$B/plugins/$label.so"
}
echo '[ex16 plugins]'
build_plugin ex16
build_plugin ex16_nosparse -DEX16_NO_SPARSE=1
build_plugin ex16_noesc -DEX16_NO_ESC=1
build_plugin ex16_noesc3 -DEX16_NO_ESC3=1
build_plugin ex16_noesc4 -DEX16_NO_ESC4=1
build_plugin ex16_nosp2 -DEX16_NO_SP2=1
build_plugin ex16_oldpred -DEX16_BEST_PRED=0
gcc $CF -I "$E" -I "$P/plugins" -DEX16_COUNTERS -DEX16_NAME='"ex16_count"' "$E/ex16_plugin.c" -o "$B/plugins/ex16_count.so"

echo '[tests]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/tests_ex16.c" -o "$B/tests_ex16"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/real_check.c" -o "$B/real_check"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/count_stats.c" -o "$B/count_stats"
"$B/tests_ex16"

echo '[hashes]'
sha256sum "$E/ex16_yuv.h" "$E/ex16_plugin.c" "$E/tests_ex16.c" "$E/real_check.c" "$B"/plugins/*.so "$B/perf_driver" > "$B/build_sha256.txt"
echo '[build complete]'
