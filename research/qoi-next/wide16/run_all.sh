#!/bin/bash
# Run full wide16 verification over bin/data for all six layouts (verification only).
# Usage (from worktree root): bash research/qoi-next/wide16/run_all.sh
# Logs go to ignored bin/qoi-next-research/build-wide16/logs/.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-wide16
W=research/qoi-next/wide16
mkdir -p "$W/results/raw" "$B/logs"

if [ ! -x "$B/wide_runner" ]; then
    echo "wide_runner missing; running build_wide16.sh first"
    bash "$W/build_wide16.sh"
fi

rc_total=0
run_layout() {
    local layout="$1"; shift
    echo "[wide16] verify $layout"
    set +e
    "$B/wide_runner" --manifest "$W/manifests/$layout.tsv" "$@" \
        --out "$W/results/raw/verify_$layout.tsv" --progress-every 25 \
        > "$B/logs/run_$layout.log" 2>&1
    local rc=$?
    set -e
    echo "  rc=$rc"
    tail -n 5 "$B/logs/run_$layout.log" | sed 's/^/  /'
    if [ "$rc" -ne 0 ]; then rc_total=1; fi
}

run_layout rgb24 \
    --plugin "$B/plugins/ex16_rgb_final.so:ex16rgb_final" \
    --plugin "$B/plugins/qoi_c.so:qoi_c"
run_layout rgba32 \
    --plugin "$B/plugins/ex16_rgb_final.so:ex16rgb_final" \
    --plugin "$B/plugins/qoi_c.so:qoi_c"
run_layout i420 \
    --plugin "$B/plugins/ex16_yuv.so:ex16" \
    --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_layout yuva420p \
    --plugin "$B/plugins/ex16_yuv.so:ex16" \
    --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_layout nv12 \
    --plugin "$B/plugins/ex16_yuv.so:ex16" \
    --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_layout nv12a \
    --plugin "$B/plugins/ex16_yuv.so:ex16" \
    --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"

echo "[wide16] analyze"
set +e
python3 -B "$W/analyze.py" > "$B/logs/analyze.log" 2>&1
rc_an=$?
python3 -B "$W/recompute_exp16.py" > "$B/logs/recompute_exp16.log" 2>&1
rc_rec=$?
set -e
cat "$B/logs/analyze.log"
echo "--- recompute_exp16 ---"
cat "$B/logs/recompute_exp16.log"
echo "[wide16] analyze_rc=$rc_an recompute_rc=$rc_rec verify_rc=$rc_total"
if [ "$rc_an" -ne 0 ] || [ "$rc_rec" -ne 0 ]; then rc_total=1; fi
exit "$rc_total"
