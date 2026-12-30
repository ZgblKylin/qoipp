#!/usr/bin/env bash
# gate22 build: frozen headers + plugins + perf_driver + bench_gate422 + yuvbench into ignored build-gate22.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-gate22
G=research/qoi-next/gate22
P=research/qoi-next/perf14
C=research/qoi-next/c99ref21_core
Y=research/qoi-next/c99ref21_yuv
E19=research/qoi-next/exp19_rgb
E19Y=research/qoi-next/exp19_yuv
S='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror'
mkdir -p "$B/plugins" "$B/logs" "$B/quiet" "$B/verify" "$B/sizes"
echo "[gate22 build] $(date -Iseconds) root=$ROOT gcc=$(gcc --version | head -1)"
g++ -O2 -std=c++14 -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
gcc -O2 -std=c99 -fPIC -shared -I"$P/plugins" -Ithird_party "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc $S -fPIC -shared -I"$E19" -I"$P/plugins" -DP14_NAME='"qoi_plus19"' "$E19/qoi_plus_plugin.c" -o "$B/plugins/qoi_plus19.so"
gcc $S -fPIC -shared -I"$C" -I"$P/plugins" -DP14_NAME='"qpu21"' "$C/qpu_plugin.c" -o "$B/plugins/qpu21.so"
gcc $S -fPIC -shared -I"$E19Y" -I"$P/plugins" -DQY_NAME='"exp19yuv"' "$E19Y/exp19_plugin.c" -o "$B/plugins/exp19yuv.so"
gcc $S -fPIC -shared -I"$Y" -I"$P/plugins" "$Y/c99ref21_plugin.c" -o "$B/plugins/ref21yuv.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -I"$P/plugins" "$P/plugins/perf_lz4_plugin.c" -llz4 -o "$B/plugins/lz4_fast.so"
gcc $S -I"$Y" "$G/bench_gate422.c" -llz4 -o "$B/bench_gate422"
gcc $S -I"$C" -Ithird_party "$C/tests/yuvbench.c" -o "$B/yuvbench"
sha256sum "$C/qoi_unified.h" "$C/qoi_unified_core.h" "$Y/qoi_yuv.h" "$E19/qoi_plus.h" "$E19Y/qoi_yuv.h" "$E19Y/qoi_yuv_api.h" third_party/qoi.h third_party/qoy.h "$G/bench_gate422.c" "$G/build_gate22.sh" "$G/run_gate22.py" "$G/analyze_gate22.py" "$G/audit_inputs.py" "$G/check_quiet.sh" "$B/perf_driver" "$B/bench_gate422" "$B/yuvbench" "$B/plugins/qoi_c.so" "$B/plugins/qoi_plus19.so" "$B/plugins/qpu21.so" "$B/plugins/exp19yuv.so" "$B/plugins/ref21yuv.so" "$B/plugins/qoy_e2e.so" "$B/plugins/lz4_fast.so" > "$B/build_sha256.txt"
echo "[gate22 build] binaries built; sha256 -> $B/build_sha256.txt"
cat "$B/build_sha256.txt"
