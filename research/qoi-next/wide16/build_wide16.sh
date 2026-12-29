#!/bin/bash
# Build wide16 verification runner + plugins (WSL x86-64, scalar, no -march=native).
# Run from the worktree root: bash research/qoi-next/wide16/build_wide16.sh
# Writes only to ignored bin/qoi-next-research/build-wide16/.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-wide16
E=research/qoi-next/wide16
P=research/qoi-next/perf14
Y=research/qoi-next/exp16_yuv
R=research/qoi-next/exp16_rgb
mkdir -p "$B/plugins" "$B/logs" "$B/results"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "wide16 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "ROOT=$ROOT"
echo "[source hashes]"
sha256sum "$Y/ex16_yuv.h" "$Y/ex16_plugin.c" "$R/ex16_rgb.h" "$R/ex16_rgb_plugin.c" \
    "$P/plugins/perf_plugin.h" "$P/plugins/perf_qoi_plugin.c" "$P/plugins/perf_qoy_plugin.c" \
    "$E/wide_runner.c"

echo "[upstream qoi_c plugin]"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" \
    "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"

echo "[upstream qoy_e2e plugin]"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 \
    "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"

echo "[ex16 YUV prototype plugin]"
CFY='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared'
gcc $CFY -I "$Y" -I "$P/plugins" -DEX16_NAME='"ex16"' \
    "$Y/ex16_plugin.c" -o "$B/plugins/ex16_yuv.so"

echo "[ex16 RGB prototype plugin: final variant ex16rgb_final]"
CFR='-std=c99 -O2 -Wall -Wextra -fPIC -shared'
gcc $CFR -I "$R" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_final"' \
    -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 \
    -DEX16RGB_CACHE_KIND0=0 -DEX16RGB_CACHE_PAL=0 \
    "$R/ex16_rgb_plugin.c" -o "$B/plugins/ex16_rgb_final.so"

echo "[wide16 runner]"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$P/plugins" \
    "$E/wide_runner.c" -o "$B/wide_runner" -ldl

echo "[perf14 perf_driver: optional short screening timing only]"
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"

echo "[hashes]"
sha256sum "$Y/ex16_yuv.h" "$Y/ex16_plugin.c" "$R/ex16_rgb.h" "$R/ex16_rgb_plugin.c" \
    "$P/plugins/perf_plugin.h" "$P/plugins/perf_qoi_plugin.c" "$P/plugins/perf_qoy_plugin.c" \
    "$E/wide_runner.c" "$B"/plugins/*.so "$B/wide_runner" "$B/perf_driver" > "$B/build_sha256.txt"
echo "[build complete]"
