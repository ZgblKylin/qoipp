#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"; cd "$ROOT"
B=bin/qoi-next-research/round10-verify/build; S=research/qoi-next/round10-verify/src
g++ -std=c++20 -O2 -I"$S" -o "$B/verify10_negative" "$S/verify10_negative.cpp" 2>"$B/negative_build.log"
set +e
"$B/verify10_negative" --out-csv research/qoi-next/round10-verify/results/negative_tests.csv \
  --rgba-actual bin/qoi-next-research/build-rgba10/streams/rgba10/real_icon_ignore.qna9v2-rgba \
  --yuva-actual bin/qoi-next-research/build-yuva10/streams/round9_holdout/r9a18.qna9v2-yuva \
  --rgba-old bin/qoi-next-research/round10-verify/streams-old/r9a18.qna9-rgba \
  --yuva-old bin/qoi-next-research/round10-verify/streams-old/r9a18.qna9-yuva \
  --out-dir bin/qoi-next-research/round10-verify/tmp > bin/qoi-next-research/round10-verify/negative.log 2>&1
echo NEGATIVE_RC=$?
tail -1 bin/qoi-next-research/round10-verify/negative.log
