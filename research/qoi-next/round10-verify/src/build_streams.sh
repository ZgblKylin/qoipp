#!/usr/bin/env bash
# Build independent round10 stream decoder/re-encoder.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../../../.." && pwd)"; cd "$ROOT"
B=bin/qoi-next-research/round10-verify/build
S=research/qoi-next/round10-verify/src
g++ -std=c++20 -O2 -Wall -Wextra -I"$S" -o "$B/verify10_streams" "$S/verify10_streams.cpp"
echo BUILD_STREAMS_OK
