#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"; cd "$ROOT"
B=bin/qoi-next-research/round10-verify/build; S=research/qoi-next/round10-verify/src
g++ -std=c++20 -O2 -I"$S" -o "$B/verify10_i420" "$S/verify10_i420.cpp"
"$B/verify10_i420" --manifest research/qoi-next/round10-verify/results/i420_manifest.tsv --out-csv research/qoi-next/round10-verify/results/verify_i420_flags7.csv
