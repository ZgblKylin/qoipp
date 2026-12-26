#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"; cd "$ROOT"
B=bin/qoi-next-research/round10-verify/build; S=research/qoi-next/round10-verify/src
g++ -std=c++20 -O2 -Wall -Wextra -I"$S" -o "$B/verify10_negative" "$S/verify10_negative.cpp"
echo BUILD_NEGATIVE_OK
