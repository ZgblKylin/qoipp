#!/usr/bin/env bash
# Build the current reference plus a past release in separate C99 translation
# units, with identical flags. Run from the repo root, e.g.
#   bash benchmark/next/versions.sh REV build-qn/pair
set -euo pipefail
rev=$(git rev-parse --verify "$1^{commit}")
exe=$2
tmp=$(mktemp -d)
trap 'rm -f "$tmp/qoi_next.h" "$tmp/prev.o"; rmdir "$tmp"' EXIT
git show "$rev:include/qoi_next.h" > "$tmp/qoi_next.h"
flags=(-std=c99 -O3 -DNDEBUG)
rename=()
for fn in size bound info encode_into decode_into encode decode; do
    rename+=("-Dqoi_next_$fn=prev_$fn")
done
cc=${CC:-cc}
"$cc" "${flags[@]}" "${rename[@]}" -I"$tmp" -c benchmark/next/reference.c -o "$tmp/prev.o"
extra=()
if [[ -n ${LZ4_DIR:-} ]]; then
    extra=(-DHAVE_LZ4 -I"$LZ4_DIR" "$LZ4_DIR/lz4.c")
fi
"$cc" "${flags[@]}" -DHAVE_NEXT -DHAVE_PREVIOUS -Iinclude -isystem third_party \
    benchmark/next/{compare,reference}.c "$tmp/prev.o" "${extra[@]}" -o "$exe"
echo "Built $exe with upstream, $rev and the working tree"
