#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp19_yuv
B=bin/qoi-next-research/build-exp19-yuv
mkdir -p "$B/logs" "$E/results"
bash "$E/check.sh" > "$E/results/check_final.txt" 2>&1
python3 -B "$E/verify_all.py" > "$E/results/verify_final.txt" 2>&1
python3 -B "$E/bench.py" i420_strat 3 80 20 > "$E/results/timing_i420_stdout.txt" 2>&1
python3 -B "$E/bench.py" yuva_strat 3 80 20 > "$E/results/timing_yuva_stdout.txt" 2>&1
echo ALL_DONE
