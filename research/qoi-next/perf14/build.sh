#!/usr/bin/env bash
# Build perf14 harness artifacts in ignored bin/qoi-next-research/build-perf14 only.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
P=research/qoi-next/perf14
B=bin/qoi-next-research/build-perf14
mkdir -p "$B/bin" "$B/plugins" "$B/logs" "$B/probes" "$B/verify"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "perf14 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
echo "ROOT=$ROOT"

echo '[probe headers]'
python3 -B "$P/make_variants.py" > "$B/logs/make_variants.log"
cat "$B/logs/make_variants.log"

echo '[driver]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"

QNFLAGS='-O2 -std=c99 -Wall -Wextra -Wshadow -Werror -fPIC -shared'
build_qn() {
    local label="$1" inc="$2" extra=""
    shift 2
    gcc $QNFLAGS -I"$inc" -I"$P/plugins" "$@" -DP14_NAME="\"$label\"" -DP14_INFO="\"perf14 QNC2 bench-only probe $label\"" "$P/plugins/perf_qn_plugin.c" -o "$B/plugins/$label.so"
}
echo '[QNC2 probe plugins]'
build_qn qn_base "$B/probes/refpre"
build_qn qn_common "$B/probes/common"
build_qn qn_pruned "$B/probes/pruned"
build_qn qn_nogap "$B/probes/nogap"
# Counting build is separate and never used for timing.
gcc $QNFLAGS -I"$B/probes/pruned" -I"$P/plugins" -DQN_PROBE_COUNTERS -DP14_NAME="\"qn_count\"" -DP14_INFO="\"perf14 QNC2 gap8 counting-only variant\"" "$P/plugins/perf_qn_plugin.c" -o "$B/plugins/qn_count.so"
echo '[QNC2 original output references, public only]'
build_qn qn798 research/qoi-next/c99ref12 -DP14_NO_INTO
build_qn qn_copy799_orig research/qoi-next/copy799 -DP14_NO_INTO
build_qn qn_merged research/qoi-next/c99ref14 -DP14_NO_INTO

echo '[upstream QOI/QOY/LZ4 plugins]'
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=0 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_core.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -I"$P/plugins" "$P/plugins/perf_lz4_plugin.c" -llz4 -o "$B/plugins/lz4_fast.so"

echo '[hashes]'
sha256sum research/qoi-next/copy799/qoi_next.h research/qoi-next/c99ref12/qoi_next.h \
    research/qoi-next/c99ref14/qoi_next.h third_party/qoi.h third_party/qoy.h \
    "$B"/probes/*/qoi_next.h "$B"/plugins/*.so "$B/perf_driver" > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"
echo '[build complete]'
