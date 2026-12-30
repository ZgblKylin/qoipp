#!/bin/bash
# wide22 build: frozen c99ref21_core (QP) + c99ref21_yuv (QNC4) plugins, wide16 runner,
# derived 4:2:2 runner, c99ref21_core-based monotonic444. Writes only to ignored
# bin/qoi-next-research/build-wide22/ and research/qoi-next/wide22/results/logs/.
# Run from anywhere: bash research/qoi-next/wide22/build_wide22.sh
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-wide22
W=research/qoi-next/wide22
C=research/qoi-next/c99ref21_core
Y=research/qoi-next/c99ref21_yuv
P=research/qoi-next/perf14
E16=research/qoi-next/wide16
mkdir -p "$B/plugins" "$B/logs" "$W/results/logs" "$W/results/raw"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "wide22 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "ROOT=$ROOT"
STRICT='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror'

echo "[frozen header SHA-256 check]"
sha256sum -c - <<'EOF'
b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f  research/qoi-next/c99ref21_core/qoi_unified.h
a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c  research/qoi-next/c99ref21_core/qoi_unified_core.h
4a4c26d5468ee1481ee79c70fafa2f8fe9e31a20410f75c8cee486b794ee76bd  research/qoi-next/c99ref21_core/qpu_plugin.c
553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3  research/qoi-next/c99ref21_yuv/qoi_yuv.h
3054e516c950b7380858bc3d3eaff58a6f22af4efc49ab265f4c35d67d559e4b  research/qoi-next/c99ref21_yuv/c99ref21_plugin.c
EOF

echo "[input SHA-256]"
sha256sum "$C/qoi_unified.h" "$C/qoi_unified_core.h" "$C/qpu_plugin.c" \
  "$Y/qoi_yuv.h" "$Y/c99ref21_plugin.c" "$E16/wide_runner.c" "$E16/make_manifests.py" \
  "$P/plugins/perf_plugin.h" "$P/plugins/perf_qoi_plugin.c" "$P/plugins/perf_qoy_plugin.c" \
  "$W/derived_runner.c" "$W/monotonic444_ref21.c" "$W/analyze.py" "$W/build_wide22.sh" \
  "$W/run_all.sh" "$W/make_tasks.py" | tee "$W/results/sha256_inputs.txt"

echo "[QP core plugin qpu21: frozen c99ref21_core/qpu_plugin.c]"
gcc $STRICT -fPIC -shared -I"$C" -I"$P/plugins" -DP14_NAME='"qpu21"' \
    "$C/qpu_plugin.c" -o "$B/plugins/qpu21.so"

echo "[QNC4 plugin ref21yuv: frozen c99ref21_yuv/c99ref21_plugin.c]"
gcc $STRICT -fPIC -shared -I"$Y" -I"$P/plugins" \
    "$Y/c99ref21_plugin.c" -o "$B/plugins/ref21yuv.so"

echo "[upstream qoi_c plugin (third_party/qoi.h)]"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" \
    "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"

echo "[upstream qoy_e2e plugin (third_party/qoy.h, e2e conversion)]"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 \
    "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"

echo "[wide16 runner binary (used read-only)]"
gcc $STRICT -I"$P/plugins" "$E16/wide_runner.c" -ldl -o "$B/wide_runner"

echo "[derived 4:2:2 runner: frozen QNC4 API]"
gcc $STRICT -I"$Y" "$W/derived_runner.c" -o "$B/derived_runner"

echo "[monotonic444_ref21: frozen c99ref21_core planar444 + QNC4]"
gcc $STRICT -I"$C" -I"$Y" "$W/monotonic444_ref21.c" -o "$B/monotonic444_ref21"

echo "[strict compile transcripts x86-64]"
gcc $STRICT -I"$Y" -c "$W/derived_runner.c" -o /dev/null > "$W/results/logs/strict_x86_derived_runner.txt" 2>&1
gcc $STRICT -I"$C" -I"$Y" -c "$W/monotonic444_ref21.c" -o /dev/null > "$W/results/logs/strict_x86_monotonic444.txt" 2>&1
gcc $STRICT -I"$P/plugins" -c "$E16/wide_runner.c" -o /dev/null > "$W/results/logs/strict_x86_wide_runner.txt" 2>&1

if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
    echo "[aarch64 optional strict compile]"
    aarch64-linux-gnu-gcc $STRICT -I"$Y" -c "$W/derived_runner.c" -o "$B/logs/derived_runner_a64.o" \
        > "$W/results/logs/strict_aarch64_derived_runner.txt" 2>&1
    aarch64-linux-gnu-gcc $STRICT -I"$C" -I"$Y" -c "$W/monotonic444_ref21.c" -o "$B/logs/monotonic444_a64.o" \
        > "$W/results/logs/strict_aarch64_monotonic444.txt" 2>&1
    aarch64-linux-gnu-gcc $STRICT -fPIC -I"$C" -I"$P/plugins" -c "$C/qpu_plugin.c" -o "$B/logs/qpu_plugin_a64.o" \
        > "$W/results/logs/strict_aarch64_qpu_plugin.txt" 2>&1
    aarch64-linux-gnu-gcc $STRICT -fPIC -I"$Y" -I"$P/plugins" -c "$Y/c99ref21_plugin.c" -o "$B/logs/ref21_plugin_a64.o" \
        > "$W/results/logs/strict_aarch64_ref21_plugin.txt" 2>&1
    echo "aarch64 strict compile OK (objects only; runtime aarch64 already covered by frozen-core tests)"
else
    echo "aarch64-linux-gnu-gcc not found; optional step skipped" | tee "$W/results/logs/strict_aarch64_skipped.txt"
fi

echo "[build done]"
ls -l "$B/plugins" "$B/wide_runner" "$B/derived_runner" "$B/monotonic444_ref21"
