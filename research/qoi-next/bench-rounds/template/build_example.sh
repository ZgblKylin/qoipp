#!/usr/bin/env bash
# Build the example four-layout adapter around c99ref12 qoi_next.h (gcc -O2 -std=c99).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/plugins"}
mkdir -p "$out_dir"
CC=${CC:-gcc}
CFLAGS=${CFLAGS:--O2 -std=c99 -fPIC -shared -Wall -Wextra}
# shellcheck disable=SC2086
$CC $CFLAGS -I"$script_dir" -I"$root/research/qoi-next/c99ref12" -o "$out_dir/example_c99ref.so" "$script_dir/example_plugin_c99ref.c"
echo "built $out_dir/example_c99ref.so"
