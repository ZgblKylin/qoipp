#!/usr/bin/env bash
# Re-run container10 prototype build, self-tests, 45-item measurement, stream emission and independent check.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
OUT="bin/qoi-next-research/build-container10"
RES="research/qoi-next/container10/results"
mkdir -p "$OUT" "$RES"
bash research/qoi-next/container10/build.sh
./"$OUT/qnc2_test" | tee "$RES/selftest.log"
./"$OUT/qnc2_compare" > "$RES/comparison.log"
cat "$RES/summary.txt"
python3 research/qoi-next/container10/emit_streams.py
python3 research/qoi-next/container10/verify_results.py | tee "$RES/independent_verify.log"
echo "container10 run_all: OK"
