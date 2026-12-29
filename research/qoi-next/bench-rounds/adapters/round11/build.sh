#!/usr/bin/env bash
# Build round-11 bench plugins for group g6.
# gcc/g++ -O2 (C99 / C++17 as required by rgba11+ yuva11 headers); no -march=native, no SIMD flags.
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
tpl="$root/research/qoi-next/bench-rounds/template"
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g6/plugins"}
mkdir -p "$out_dir"
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -I"$tpl" -I"$root/research/qoi-next/c99ref11" -o "$out_dir/r11_c99ref11.so" "$script_dir/plugin_c99ref11.c"
g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -I"$tpl" -I"$root/research/qoi-next/rgba11" -o "$out_dir/r11_rgba11.so" "$script_dir/plugin_rgba11.cpp"
g++ -O2 -std=c++17 -fPIC -shared -Wall -Wextra -I"$tpl" -I"$root/research/qoi-next/yuva11" -o "$out_dir/r11_yuva11.so" "$script_dir/plugin_yuva11.cpp"
echo "built r11 plugins in $out_dir"
