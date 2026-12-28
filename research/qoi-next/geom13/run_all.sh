#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 research/qoi-next/geom13/tests/run_tests.py
