#!/usr/bin/env bash
# Build the round 2 tiers-fast adapter plugins (main TIERS_FULL + optional TIERS_2_4).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g1/plugins"}
mkdir -p "$out_dir"
CXX=${CXX:-g++}
CXXFLAGS="-O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter"
$CXX $CXXFLAGS \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/tiers-fast" \
    -o "$out_dir/r02_tiers.so" "$script_dir/r02_tiers.cpp"
$CXX $CXXFLAGS -DR02_POLICY_2_4=1 \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/tiers-fast" \
    -o "$out_dir/r02_tiers_2_4.so" "$script_dir/r02_tiers.cpp"
echo "built $out_dir/r02_tiers.so"
echo "built $out_dir/r02_tiers_2_4.so"
