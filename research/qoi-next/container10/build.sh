#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
cd "$ROOT"
OUT="bin/qoi-next-research/build-container10"
mkdir -p "$OUT" research/qoi-next/container10/results
g++ -std=c++17 -O2 -Wall -Wextra -I research/qoi-next/container10 research/qoi-next/container10/qnc2_test.cpp -o "$OUT/qnc2_test"
g++ -std=c++17 -O2 -Wall -Wextra -I research/qoi-next/container10 research/qoi-next/container10/qnc2_compare.cpp -o "$OUT/qnc2_compare"
g++ -std=c++17 -O2 -Wall -Wextra -I research/qoi-next/container10 research/qoi-next/container10/qnc2_tool.cpp -o "$OUT/qnc2_tool"
echo "built qnc2_test qnc2_compare qnc2_tool in $OUT"
