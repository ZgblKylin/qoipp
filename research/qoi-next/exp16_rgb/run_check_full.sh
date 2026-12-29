#!/bin/bash
set -o pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
bash research/qoi-next/exp16_rgb/check.sh > bin/qoi-next-research/build-exp16-rgb/check_full.log 2>&1
rc=$?
echo EXIT=$rc
tail -25 bin/qoi-next-research/build-exp16-rgb/check_full.log
