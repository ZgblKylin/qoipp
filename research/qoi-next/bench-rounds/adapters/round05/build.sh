#!/usr/bin/env bash
# Build the round 5 alpha adapter plugins (main r05_alpha + optional r05_geom).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g3/plugins"}
mkdir -p "$out_dir"
CXX=${CXX:-g++}
CXXFLAGS="-O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter"
$CXX $CXXFLAGS \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/alpha" \
    -o "$out_dir/r05_alpha.so" "$script_dir/r05_alpha.cpp"
$CXX $CXXFLAGS \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/geometry" \
    -o "$out_dir/r05_geom.so" "$script_dir/r05_geom.cpp"
echo "built $out_dir/r05_alpha.so"
echo "built $out_dir/r05_geom.so"
