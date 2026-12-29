#!/bin/bash
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/c99ref17
B=bin/qoi-next-research/build-ref17
P=research/qoi-next/perf14
mkdir -p "$B/plugins" "$B/logs" "$E/results"
: > "$B/logs/build.log"
exec > >(tee -a "$B/logs/build.log") 2>&1
echo "QNC3-c99ref17 build $(date -Iseconds)"
gcc --version | head -1
python3 -B "$E/count_lines.py" | tee "$E/results/line_count.txt" || true
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E" -I"$P/plugins" "$E/qnc3_plugin.c" -o "$B/plugins/qnc3.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/real_check.c" -o "$B/real_check"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/tests/ref16_wrap.c" -o "$B/ref16_wrap.o"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" -c "$E/tests/ref17_wrap.c" -o "$B/ref17_wrap.o"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror "$E/tests/stream_cmp.c" "$B/ref16_wrap.o" "$B/ref17_wrap.o" -o "$B/stream_cmp"
echo '[O2 synthetic]'
"$B/test_qnc3" | tee "$E/results/test_o2.txt"
echo '[strict compile transcript]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests/test_qnc3.c" -o "$B/test_qnc3_strict" > "$B/logs/strict_compile.txt" 2>&1
echo "strict compile exit=$?" >> "$B/logs/strict_compile.txt"
cat "$B/logs/strict_compile.txt"
sha256sum "$E/qoi_next.h" "$E/qnc3_plugin.c" "$E/tests/test_qnc3.c" "$E/tests/real_check.c" "$E/tests/stream_cmp.c" "$B/plugins/"*.so "$B/perf_driver" "$B/stream_cmp" > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"
echo '[build complete]'
