#!/usr/bin/env bash
# Build the round 1 prototype adapter plugin.
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/groups/g1/plugins"}
mkdir -p "$out_dir"
gcc -O2 -std=c99 -DNDEBUG -fPIC -shared -Wall -Wextra \
    -I"$root/research/qoi-next/bench-rounds/template" \
    -I"$root/research/qoi-next/prototype" \
    -o "$out_dir/r01_proto.so" \
    "$script_dir/r01_proto.c" \
    "$root/research/qoi-next/prototype/qoi_next_proto.c"
echo "built $out_dir/r01_proto.so"
