#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
OUT="bin/qoi-next-research/build-yuva11"
RES="research/qoi-next/yuva11/results"
export PYTHONDONTWRITEBYTECODE=1
bash research/qoi-next/yuva11/build.sh
"$OUT/yuva11_test" "$RES/tests_summary.json" | tee "$RES/tests.log"
"$OUT/yuva11_compare" "$ROOT" | tee "$OUT/compare_summary.txt"
cp "$OUT/compare_summary.txt" "$RES/actual_summary.txt"
python3 research/qoi-next/yuva11/legacy_check.py | tee "$OUT/legacy_check.log"
cp "$OUT/legacy_check.log" "$RES/legacy_check.log"
python3 research/qoi-next/yuva11/verify_results.py | tee "$RES/verify.log"
python3 research/qoi-next/yuva11/make_manifest.py
echo "yuva11 run_all complete"
