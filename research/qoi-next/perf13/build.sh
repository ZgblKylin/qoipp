#!/usr/bin/env bash
# Build perf13 harness artifacts in ignored bin/qoi-next-research/build-perf13 only.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
P=research/qoi-next/perf13
B=bin/qoi-next-research/build-perf13
mkdir -p "$B/bin" "$B/plugins" "$B/vendor" "$B/logs" "$B/results" "$B/verification"
CFLAGS="-O2 -std=c99 -Wall -Wextra"
CXXFLAGS="-O2 -std=c++14 -Wall -Wextra"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "perf13 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
echo "ROOT=$ROOT"

echo '[driver]'
g++ $CXXFLAGS -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/bin/perf_driver"

echo '[QOI Next plugins]'
build_qn() {
    local label="$1" inc="$2" info="$3"
    gcc $CFLAGS -fPIC -shared -I"$inc" -I"$P/plugins" \
        -DP13_NAME="\"$label\"" -DP13_INFO="\"$info\"" \
        "$P/plugins/perf_qn_plugin.c" -o "$B/plugins/$label.so"
}
build_qn qn798 research/qoi-next/c99ref12 'c99ref12 formal 798 whole-image; QNC2 four layouts; malloc/free per API'
build_qn qn873 research/qoi-next/c99ref11 'c99ref11 historical 873 whole-image; QNC2 four layouts; malloc/free per API'
build_qn qn10ref research/qoi-next/c99ref10 'c99ref10 historical whole-image; RGBA 0x04 / YUVA 0x0D; validation reference'
build_qn qn_copy799 research/qoi-next/copy799 'copy799 short-RUN to COPY_UP encoder candidate; decoder unchanged; 0x24; whole-image'
for d in "$B"/variants/*/; do
    name=$(basename "$d")
    build_qn "qn_$name" "$d" "perf13 bench-only variant $name"
done

echo '[upstream QOI/QOY/LZ4 plugins]'
gcc $CFLAGS -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc $CFLAGS -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_c.so"
gcc $CFLAGS -fPIC -shared -I"$P/plugins" "$P/plugins/perf_lz4_plugin.c" -llz4 -o "$B/plugins/lz4_fast.so"

echo '[stream13 snapshot + plugins]'
cp research/qoi-next/stream13/stream13_codec.hpp "$B/vendor/stream13_codec.hpp"
STREAM_SHA=$(sha256sum "$B/vendor/stream13_codec.hpp" | awk '{print $1}')
echo "$STREAM_SHA  vendor/stream13_codec.hpp" > "$B/vendor/stream13_codec.sha256"
build_stream() {
    local label="$1" staged="$2" mode="$3" chunk="$4"
    g++ $CXXFLAGS -fPIC -shared -I"$B/vendor" -I"$P/plugins" \
        -DP13_NAME="\"$label\"" -DP13_STREAM_STAGED="$staged" -DP13_STREAM_MODE="$mode" \
        -DP13_STREAM_CHUNK="$chunk" -DP13_STREAM_SRC="\"$STREAM_SHA\"" \
        -DP13_INFO="\"stream13 C++14 prototype\"" \
        "$P/plugins/perf_stream_plugin.cpp" -o "$B/plugins/$label.so"
}
build_stream stream_staged 1 0 0
build_stream stream_replay 0 0 0
build_stream stream_rowsink 1 1 0
build_stream stream_chunk64 1 0 64
build_stream stream_chunk4096 1 0 4096
build_stream stream_chunk65536 1 0 65536

echo '[hashes]'
sha256sum research/qoi-next/c99ref12/qoi_next.h research/qoi-next/c99ref11/qoi_next.h \
    research/qoi-next/c99ref10/qoi_next.h research/qoi-next/copy799/qoi_next.h \
    third_party/qoi.h third_party/qoy.h "$B/vendor/stream13_codec.hpp" > "$B/build_info_sha256.txt"
cat "$B/build_info_sha256.txt"
ls -l "$B/plugins" "$B/bin"
echo '[build complete]'
