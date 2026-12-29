#!/bin/bash
# EX16 RGB/RGBA prototype build (WSL x86-64, scalar, no -march=native). Run from worktree root.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
B=bin/qoi-next-research/build-exp16-rgb
E=research/qoi-next/exp16_rgb
P=research/qoi-next/perf14
mkdir -p "$B"
g++ -O2 -std=c++14 "$P/perf_driver.cpp" -ldl -o "$B/driver"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -I third_party -I "$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/qoi_c.so"
CF="-std=c99 -O2 -Wall -Wextra -fPIC -shared"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb"' "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_notrans"' -DEX16RGB_TRANSFORM=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_notrans.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_nopal"' -DEX16RGB_PALETTE=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_nopal.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2"' -DEX16RGB_B2=1 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2_notrans"' -DEX16RGB_B2=1 -DEX16RGB_TRANSFORM=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2_notrans.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r"' -DEX16RGB_B2R=1 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_g0"' -DEX16RGB_B2R=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_g0.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_notrans"' -DEX16RGB_B2R=1 -DEX16RGB_TRANSFORM=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_notrans.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_nopal"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_nopal.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_b"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_b.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_c"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 -DEX16RGB_UP=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_c.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_final"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 -DEX16RGB_CACHE_KIND0=0 -DEX16RGB_CACHE_PAL=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_final.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_final_noup"' -DEX16RGB_B2R=1 -DEX16RGB_PALETTE=0 -DEX16RGB_ESCAPE=0 -DEX16RGB_CACHE_KIND0=0 -DEX16RGB_CACHE_PAL=0 -DEX16RGB_UP=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_final_noup.so"
gcc $CF -I "$E" -I "$P/plugins" -DEX16RGB_NAME='"ex16rgb_b2r_mask_g0"' -DEX16RGB_B2=1 -DEX16RGB_B2R=1 -DEX16RGB_PAL_GATE_RGB=0 -DEX16RGB_PAL_GATE_RGBA=0 "$E/ex16_rgb_plugin.c" -o "$B/ex16rgb_b2r_mask_g0.so"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" -DEX16RGB_B2=1 "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_b2"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" -DEX16RGB_B2R=1 "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_b2r"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" -DEX16RGB_B2=1 -DEX16RGB_B2R=1 "$E/tests_ex16_rgb.c" -o "$B/tests_ex16_rgb_b2rm"
"$B/tests_ex16_rgb"
"$B/tests_ex16_rgb_b2"
"$B/tests_ex16_rgb_b2r"
"$B/tests_ex16_rgb_b2rm"
ls "$B"/*.so > "$B/plugins.txt"
echo "built $(wc -l < "$B/plugins.txt") plugins, driver, tests"
