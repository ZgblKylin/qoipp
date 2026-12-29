#!/usr/bin/env bash
# Build the two upstream reference plugins (gcc -O2 -std=c99 -fPIC -shared).
set -euo pipefail
script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
root=$(cd "$script_dir/../../../.." && pwd)
out_dir=${1:-"$root/bin/qoi-next-research/build-bench-rounds/plugins"}
mkdir -p "$out_dir"
CC=${CC:-gcc}
CFLAGS=${CFLAGS:--O2 -std=c99 -fPIC -shared -Wall -Wextra}
# shellcheck disable=SC2086
$CC $CFLAGS -I"$script_dir" -I"$root/third_party" -o "$out_dir/upstream_qoi.so" "$script_dir/plugins/upstream_qoi.c"
# shellcheck disable=SC2086
$CC $CFLAGS -I"$script_dir" -I"$root/third_party" -o "$out_dir/upstream_qoy.so" "$script_dir/plugins/upstream_qoy.c"
echo "built $out_dir/upstream_qoi.so"
echo "built $out_dir/upstream_qoy.so"
