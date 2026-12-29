#!/bin/bash
# Optional short screening timing (NON-FINAL) on small stratified samples of the four
# main layouts. CPU5 pinned, public API, 3 rounds x 50 ms, 10 ms warmup. Refuses if
# another perf_driver is running or bench.lock is held. Does not touch acceptance data.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-wide16
W=research/qoi-next/wide16
mkdir -p "$B/timing" "$B/logs" "$W/results"
if [ ! -x "$B/perf_driver" ]; then
    echo "building perf_driver"
    g++ -O2 -std=c++14 -Wall -Wextra -I research/qoi-next/perf14 research/qoi-next/perf14/perf_driver.cpp -ldl -o "$B/perf_driver"
fi
python3 -B "$W/make_samples.py"

probe=$(pgrep -af 'perf_driver' | grep -v pgrep || true)
printf '%s\n' "$probe" > "$B/timing/probe_before.txt"
if [ -n "$probe" ]; then
    echo "another perf_driver is running; skipping timing (verification unaffected)"
    echo "skipped: another perf_driver running" > "$B/timing/status.txt"
    exit 0
fi
LOCK=bin/qoi-next-research/build-bench-rounds/bench.lock
if [ -e "$LOCK" ] && ! flock -n "$LOCK" -c true; then
    echo "bench.lock held; skipping timing (verification unaffected)"
    echo "skipped: bench.lock held" > "$B/timing/status.txt"
    exit 0
fi
cat /proc/loadavg > "$B/timing/loadavg_before.txt"
: > "$B/timing/status.txt"

rc_total=0
run_one() {
    local layout="$1" fmt="$2" ex16="$3" up="$4" ex16lab="$5" uplab="$6"
    local out="$B/timing/run_$layout"
    mkdir -p "$out"
    echo "[wide16 timing] $layout sample: $(grep -c . "$W/manifests/samples/${layout}_strat.tsv") lines"
    set +e
    "$B/perf_driver" --manifest "$W/manifests/samples/${layout}_strat.tsv" --format "$fmt" \
        --cpu 5 --modes public --ops encode,decode --hw-counters \
        --samples 3 --target-ms 50 --warmup-ms 10 --seed 1607 \
        --plugin "$B/plugins/${ex16}.so:${ex16lab}" \
        --plugin "$B/plugins/${up}.so:${uplab}" \
        --out "$out/raw_samples.csv" --verify-out "$out/verify.csv" --meta-out "$out/meta.tsv" \
        > "$out/driver.log" 2>&1
    local rc=$?
    set -e
    echo "  rc=$rc"
    tail -n 4 "$out/driver.log" | sed 's/^/  /'
    printf '%s rc=%s\n' "$layout" "$rc" >> "$B/timing/status.txt"
    if [ "$rc" -ne 0 ]; then rc_total=1; fi
}
run_one i420 i420 ex16_yuv qoy_e2e ex16 qoy_e2e
run_one yuva420p yuva ex16_yuv qoy_e2e ex16 qoy_e2e
run_one rgb24 rgb ex16_rgb_final qoi_c ex16rgb_final qoi_c
run_one rgba32 rgba ex16_rgb_final qoi_c ex16rgb_final qoi_c
cat /proc/loadavg > "$B/timing/loadavg_after.txt"
python3 -B "$W/analyze_timing.py"
echo "[wide16 timing] done (NON-FINAL short screening); rc=$rc_total"
exit "$rc_total"
