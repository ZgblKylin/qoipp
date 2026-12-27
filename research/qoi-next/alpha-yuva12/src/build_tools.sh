#!/usr/bin/env bash
# Build read-only reference sources into this agent's ignored build dir.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-alpha-yuva12
mkdir -p "$B/streams" "$B/recon/qoy4" "$B/recon/qoy3" "$B/dec"
g++ -std=c++17 -O2 -Wall -Wextra -I research/qoi-next/yuva11 research/qoi-next/yuva11/yuva11_tool.cpp -o "$B/yuva11_tool"
gcc -O2 -Wall -Wextra -I. -o "$B/qoy_actual" research/qoi-next/round11-verify/qoy_actual.c
sha256sum "$B/yuva11_tool" "$B/qoy_actual" third_party/qoy.h research/qoi-next/yuva11/yuva11_tool.cpp research/qoi-next/yuva11/qn_yuva11.hpp research/qoi-next/round11-verify/qoy_actual.c > "$B/tool_hashes.txt"
cat "$B/tool_hashes.txt"
