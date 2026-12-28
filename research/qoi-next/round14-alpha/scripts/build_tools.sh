#!/usr/bin/env bash
# Build all read-only upstream/candidate tools into ignored build-alpha14.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-alpha14
A=research/qoi-next/round14-alpha/scripts
mkdir -p "$B/include" "$B/bin" "$B/raw" "$B/streams" "$B/qoy" "$B/qoi"
python3 -B "$A/merge_header.py" | tee "$B/merge_header.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I"$B/include" \
    research/qoi-next/copy799/qnref.c -o "$B/bin/qn14"
# third_party/qoy.h is not warning-clean; build it as shipped without -Werror.
gcc -std=c99 -O2 -Ithird_party "$A/qoy_tool.c" -o "$B/bin/qoy14"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -Ithird_party "$A/qoi_tool.c" -o "$B/bin/qoi14"
sha256sum "$B/include/qoi_next.h" "$B/bin/qn14" "$B/bin/qoy14" "$B/bin/qoi14" \
    research/qoi-next/copy799/qnref.c third_party/qoy.h third_party/qoi.h \
    "$A/qoi_tool.c" "$A/qoy_tool.c" > "$B/tool_sha256.txt"
cat "$B/tool_sha256.txt"
