#!/usr/bin/env bash
# Reproduce research/qoi-next/rate8-verify/ (WSL, from any directory).
# Reads round6 raw from ignored bin/ and the final rate8-codec streams; writes
# only this directory plus temporary build files under /tmp.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../.." && pwd)"
cd "$ROOT"
BIN="${RATE8_VERIFY_BIN:-/tmp/rate8-verify-bin}"
mkdir -p "$BIN"
CXX="${CXX:-g++}"
"$CXX" -O2 -std=c++17 -Wall -Wextra research/qoi-next/rate8-verify/rate8_verify.cpp -o "$BIN/rate8_verify"
"$CXX" -O2 -std=c++17 -Wall -Wextra -I. research/qoi-next/rate8-verify/rate8_stream_verify.cpp -o "$BIN/rate8_stream_verify"
"$CXX" -O2 -std=c++17 -fpermissive -w -I third_party research/qoi-next/rate8-verify/upstream_ref.cpp -o "$BIN/upstream_ref"
"$CXX" -O2 -std=c++17 -Wall -Wextra -I. research/qoi-next/rate8-verify/rate8_api_tests.cpp -o "$BIN/rate8_api_tests"
export RATE8_VERIFY_TOOL="$BIN/rate8_verify"
export RATE8_VERIFY_TOOL2="$BIN/rate8_stream_verify"
export RATE8_VERIFY_UPSTREAM_TOOL="$BIN/upstream_ref"
python3 research/qoi-next/rate8-verify/run_estimate.py
python3 research/qoi-next/rate8-verify/run_upstream_ref.py
python3 research/qoi-next/rate8-verify/analyze_fairness.py >/dev/null
python3 research/qoi-next/rate8-verify/analyze_padded.py >/dev/null
python3 research/qoi-next/rate8-verify/run_stream_verify.py >/dev/null
"$BIN/rate8_api_tests" research/qoi-next/rate8-verify/api_tests.csv
python3 research/qoi-next/rate8-verify/summarize_metrics.py >/dev/null
echo "rate8-verify: all steps finished"
