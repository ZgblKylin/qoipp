#!/usr/bin/env bash
# Build the round 6 adapter plugins (main r06_intalpha + optional r06_core).
# r06_core uses the integrate-core documented default -O2 -mavx2 flags (ISA variant).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g3/plugins"}
mkdir -p "$out_dir"
CXX=${CXX:-g++}
CXXFLAGS="-O2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter"
$CXX $CXXFLAGS \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/integrate-alpha" \
    -o "$out_dir/r06_intalpha.so" "$script_dir/r06_intalpha.cpp"
$CXX -O2 -mavx2 -std=c++14 -DNDEBUG -fPIC -shared -Wall -Wextra -Wno-unused-parameter \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/integrate-core" \
    -o "$out_dir/r06_core.so" "$script_dir/r06_core.cpp"
echo "built $out_dir/r06_intalpha.so"
echo "built $out_dir/r06_core.so"
