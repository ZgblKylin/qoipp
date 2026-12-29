#!/usr/bin/env bash
# Compare default C99 (previous) with opt-in SIMD (next). No emulated timing.
set -euo pipefail
exe=$1
shift
tmp=$(mktemp -d)
trap 'rm -f "$tmp/plain.o" "$tmp/simd.o"; rmdir "$tmp"' EXIT
flags=(-std=c99 -O3 -DNDEBUG -Iinclude)
cc=${CC:-cc}
rename=()
for fn in size bound info encode_into decode_into encode decode; do
    rename+=("-Dqoi_next_$fn=prev_$fn")
done
"$cc" "${flags[@]}" "${rename[@]}" -c benchmark/next/reference.c -o "$tmp/plain.o"
"$cc" "${flags[@]}" -DQOI_NEXT_SIMD "$@" -c benchmark/next/reference.c -o "$tmp/simd.o"
"$cc" "${flags[@]}" -isystem third_party -DHAVE_NEXT -DHAVE_PREVIOUS -DSKIP_UPSTREAM \
    -DCHECK_IDENTICAL benchmark/next/compare.c "$tmp/plain.o" "$tmp/simd.o" -o "$exe"
