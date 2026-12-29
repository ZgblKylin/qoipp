#!/usr/bin/env bash
# Build round-12 bench plugins for group g6.
# gcc -O2 -std=c99 for c99ref12; g++ -O2 -std=c++14 for stream12; no -march=native, no SIMD flags.
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
tpl="$root/research/qoi-next/bench-rounds/template"
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g6/plugins"}
mkdir -p "$out_dir"
gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra -I"$tpl" -I"$root/research/qoi-next/c99ref12" -o "$out_dir/r12_c99ref12.so" "$script_dir/plugin_c99ref12.c"
g++ -O2 -std=c++14 -fPIC -shared -Wall -Wextra -I"$tpl" -I"$root/research/qoi-next/stream12" -o "$out_dir/r12_stream12.so" "$script_dir/plugin_stream12.cpp"
echo "built r12 plugins in $out_dir"
