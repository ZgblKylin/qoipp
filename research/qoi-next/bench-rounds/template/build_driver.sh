#!/usr/bin/env bash
# Build the bench-rounds driver (g++ -O2 -std=c++14, no -march=native, no SIMD flags).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds"}
mkdir -p "$out_dir"
CXX=${CXX:-g++}
CXXFLAGS=${CXXFLAGS:--O2 -std=c++14 -Wall -Wextra}
# shellcheck disable=SC2086
$CXX $CXXFLAGS -o "$out_dir/qnb_driver" "$script_dir/driver.cpp" -ldl
echo "built $out_dir/qnb_driver"
