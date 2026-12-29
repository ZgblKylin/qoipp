#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
P=research/qoi-next/perf14
CF="-std=c99 -O2 -Wall -Wextra -fPIC -shared"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2_g0"' -DEX16RGB_B2=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2_g0.so"
echo built g0
