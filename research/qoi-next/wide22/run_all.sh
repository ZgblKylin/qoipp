#!/bin/bash
# wide22 full verification (verification only, no timing):
#   - wide16 six-layout mapping 1,139 items (QP 449 / QNC4 557 / NV12-NV12A 133 conversion)
#   - derived 4:2:2 i422 + yuva422p 898 items (QNC4)
#   - same-source 444 monotonicity with frozen c99ref21_core (I444/YUVA444P)
# Usage (from anywhere): bash research/qoi-next/wide22/run_all.sh
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-wide22
W=research/qoi-next/wide22
E16=research/qoi-next/wide16
D422=bin/qoi-next-research/build-c99ref21-yuv/derived/manifests
mkdir -p "$W/results/raw" "$B/logs"

if [ ! -x "$B/wide_runner" ] || [ ! -x "$B/derived_runner" ] || [ ! -x "$B/monotonic444_ref21" ]; then
    echo "wide22 binaries missing; running build_wide22.sh first"
    bash "$W/build_wide22.sh"
fi

if [ ! -f "$D422/i422.tsv" ] || [ ! -f "$D422/yuva422p.tsv" ]; then
    echo "derived 4:2:2 data missing; running c99ref21_yuv/derive_422.py (about 5-6 min)"
    python3 -B research/qoi-next/c99ref21_yuv/derive_422.py
fi

echo "[wide22] generate same-source tasks (449 rgb24/rgba32)"
python3 -B "$W/make_tasks.py" | tee "$B/logs/make_tasks.log"
if [ -f bin/qoi-next-research/build-c99ref21-yuv/derive_tasks.tsv ]; then
    if cmp -s "$B/derive_tasks.tsv" bin/qoi-next-research/build-c99ref21-yuv/derive_tasks.tsv; then
        echo "derive_tasks.tsv identical to round21 build-c99ref21-yuv copy (449 rows)" | tee "$B/logs/make_tasks.log"
    else
        echo "NOTE: derive_tasks.tsv differs in order/format from build-c99ref21-yuv copy; ids/sources checked" | tee -a "$B/logs/make_tasks.log"
    fi
fi

rc_total=0
run_wide() {
    local layout="$1"; shift
    echo "[wide22] wide16 mapping: $layout"
    set +e
    "$B/wide_runner" --manifest "$E16/manifests/$layout.tsv" "$@" \
        --out "$W/results/raw/verify_$layout.tsv" --progress-every 50 \
        > "$B/logs/run_$layout.log" 2>&1
    local rc=$?
    set -e
    tail -n 4 "$B/logs/run_$layout.log" | sed 's/^/  /'
    if [ "$rc" -ne 0 ]; then rc_total=1; fi
}

run_wide rgb24 --plugin "$B/plugins/qpu21.so:qpu21" --plugin "$B/plugins/qoi_c.so:qoi_c"
run_wide rgba32 --plugin "$B/plugins/qpu21.so:qpu21" --plugin "$B/plugins/qoi_c.so:qoi_c"
run_wide i420 --plugin "$B/plugins/ref21yuv.so:ref21yuv" --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_wide yuva420p --plugin "$B/plugins/ref21yuv.so:ref21yuv" --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_wide nv12 --plugin "$B/plugins/ref21yuv.so:ref21yuv" --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"
run_wide nv12a --plugin "$B/plugins/ref21yuv.so:ref21yuv" --plugin "$B/plugins/qoy_e2e.so:qoy_e2e"

for layout in i422 yuva422p; do
    echo "[wide22] derived 4:2:2: $layout"
    set +e
    "$B/derived_runner" --manifest "$D422/$layout.tsv" --layout "$layout" \
        --out "$W/results/raw/verify_derived_$layout.tsv" \
        > "$B/logs/run_derived_$layout.log" 2>&1
    rc_d=$?
    set -e
    tail -n 3 "$B/logs/run_derived_$layout.log" | sed 's/^/  /'
    if [ "$rc_d" -ne 0 ]; then rc_total=1; fi
done

echo "[wide22] monotonic444 with frozen c99ref21_core (I444/YUVA444P) and QNC4 (420/422)"
set +e
"$B/monotonic444_ref21" "$B/derive_tasks.tsv" "$W/results/monotonic444.csv" \
    > "$W/results/monotonic444_stdout.txt" 2> "$B/logs/monotonic444.log"
rc_mono=$?
set -e
tail -n 2 "$W/results/monotonic444_stdout.txt" | sed 's/^/  /'
if [ "$rc_mono" -ne 0 ]; then rc_total=1; fi

echo "[wide22] analyze"
set +e
python3 -B "$W/analyze.py" | tee "$B/logs/analyze.log"
rc_an=$?
set -e
echo "[wide22] verify_rc=$rc_total analyze_rc=$rc_an monotonic_rc=$rc_mono"
if [ "$rc_total" -ne 0 ] || [ "$rc_an" -ne 0 ]; then
    exit 1
fi
exit 0
