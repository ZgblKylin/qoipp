#!/usr/bin/env bash
# Build eng15 harness artifacts only in ignored bin/qoi-next-research/build-eng15.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
P=research/qoi-next/perf14
D=research/qoi-next/eng15
B=bin/qoi-next-research/build-eng15
mkdir -p "$B/plugins" "$B/logs" "$B/variants"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "eng15 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
python3 -B "$D/eng_variants.py" > "$B/logs/make_variants.log"
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/driver"
QNFLAGS='-O2 -std=c99 -Wall -Wextra -Wshadow -Werror -fPIC -shared'
build_qn() {
    local label="$1" inc="$2"
    gcc $QNFLAGS -DP14_NO_INTO -I"$inc" -I"$P/plugins" -DP14_NAME="\"$label\"" -DP14_INFO="\"eng15 probe $label\"" "$P/plugins/perf_qn_plugin.c" -o "$B/plugins/$label.so"
}
for v in ref ref15 pruned packed bitio exact color combined eng
do
    build_qn "$v" "$B/variants/$v"
done
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy.so"
sha256sum research/qoi-next/c99ref14/qoi_next.h research/qoi-next/c99ref15/qoi_next.h "$D/qoi_next.h" "$B"/variants/*/qoi_next.h "$B"/plugins/*.so "$B/driver" > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"
echo "[build complete]"
