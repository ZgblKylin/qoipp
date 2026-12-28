#!/usr/bin/env bash
# perf13 final timing wrapper (run only after lead GO and quiet-window confirmation).
set -euo pipefail
CPU=${1:?usage: run_final_measurement.sh CPU}
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-perf13
P=research/qoi-next/perf13
mkdir -p "$B/env" "$B/logs/final" "$P/results/raw_samples"
bash "$P/env_snapshot.sh" "$B/env/final_start.txt" >/dev/null
bash "$P/check_quiet.sh" > "$B/logs/final_quiet_start.txt" 2>&1
python3 "$P/run_final.py" --mode final --cpu "$CPU" 2>&1 | tee "$B/logs/final_driver.log"
bash "$P/env_snapshot.sh" "$B/env/final_end.txt" >/dev/null
bash "$P/check_quiet.sh" > "$B/logs/final_quiet_end.txt" 2>&1
python3 "$P/summarize.py" --runs-json "$P/results/final_runs.json" --out-dir "$P/results" --copy-raw
echo FINAL_DONE
