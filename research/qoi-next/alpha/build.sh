#!/usr/bin/env bash
# Build the round-5 alpha experiment into bin/qoi-next-research/build-alpha.
# Usage: build.sh [OPT_FLAGS] [target]    target: all | proto | test | bench | dump
#   OPT_FLAGS defaults to "-O2" (primary: -O2 -DNDEBUG, GCC, WSL x86-64, SSE2).
#   QNA_BUILD_DIR overrides the build directory (e.g. scalar-only variant).
# Links the untouched research/qoi-next/prototype C99 object as the independent
# {2,4} reference; the prototype source is never modified or copied.
set -euo pipefail
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/../../.." && pwd)"
BUILD="${QNA_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-alpha}"
OPT="${1:--O2}"
TARGET="${2:-all}"
CXX="${CXX:-g++}"
CC="${CC:-gcc}"
PROTO_SRC="$ROOT/research/qoi-next/prototype/qoi_next_proto.c"
ALT="$ROOT/research/qoi-next/alpha"
LEAN="$ROOT/research/qoi-next/lean-hot"
PROTO="$ROOT/research/qoi-next/prototype"
mkdir -p "$BUILD"
INC=(-I"$ALT" -I"$LEAN" -I"$PROTO")
echo "[build-alpha] root=$ROOT build=$BUILD opt=$OPT target=$TARGET"
if [ "$TARGET" = "all" ] || [ "$TARGET" = "proto" ] || [ "$TARGET" = "test" ] || [ "$TARGET" = "bench" ]; then
  "$CC" -std=c99 -O2 -DNDEBUG -Wall -Wextra -I"$PROTO" -c "$PROTO_SRC" -o "$BUILD/qoi_next_proto.o"
  echo "[build-alpha] ok: $BUILD/qoi_next_proto.o"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "test" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
      "$ALT/alpha_codec_test.cpp" "$BUILD/qoi_next_proto.o" -lm -o "$BUILD/alpha_codec_test"
  echo "[build-alpha] ok: $BUILD/alpha_codec_test"
fi
if [ "$TARGET" = "all" ] || [ "$TARGET" = "bench" ]; then
  "$CXX" $OPT -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter "${INC[@]}" \
      "$ALT/alpha_bench.cpp" -lm -o "$BUILD/alpha_bench"
  echo "[build-alpha] ok: $BUILD/alpha_bench"
fi
