#!/bin/bash
# exp20-sampling build: strict C99 x86-64 + O2/O1 sanitizer tests + perf14 plugins.
set -eo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp20_sampling
B=bin/qoi-next-research/build-exp20-sampling
P=research/qoi-next/perf14
mkdir -p "$B/plugins" "$B/logs" "$E/results"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "exp20-sampling build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
echo '[line count]'
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_plus_yuv.h" | tee "$E/results/line_count_core.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_420_iface.h" | tee "$E/results/line_count_iface.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/exp20_plugin.c" | tee "$E/results/line_count_plugin.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/qoi_420_pack.h" | tee "$E/results/line_count_pack_iface.txt" || true
python3 -B research/qoi-next/tools18/count_lines18.py "$E/exp20_pack_plugin.c" | tee "$E/results/line_count_pack_plugin.txt" || true
echo '[perf driver]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
echo '[plugins]'
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -Iresearch/qoi-next/exp19_yuv -I"$P/plugins" -DQY_NAME='"exp19yuv"' research/qoi-next/exp19_yuv/exp19_plugin.c -o "$B/plugins/exp19yuv.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E" -I"$P/plugins" -DP14_NAME='"exp20qoi444"' "$E/exp20_plugin.c" -o "$B/plugins/exp20qoi444.so"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -fPIC -shared -I"$E" -I"$P/plugins" -DP14_NAME='"exp20pack2x2"' "$E/exp20_pack_plugin.c" -o "$B/plugins/exp20pack2x2.so"
echo '[strict compile x86]'
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_exp20.c" -o "$B/tests_exp20"
"$B/tests_exp20" | tee "$E/results/tests_o2.txt"
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_exp20_pack.c" -o "$B/tests_exp20_pack"
"$B/tests_exp20_pack" | tee "$E/results/tests_pack_o2.txt"
echo '[ASan+UBSan]'
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_exp20.c" -o "$B/tests_exp20_san"
ASAN_OPTIONS=detect_leaks=1 "$B/tests_exp20_san" | tee "$E/results/tests_san.txt"
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -I"$E" "$E/tests_exp20_pack.c" -o "$B/tests_exp20_pack_san"
ASAN_OPTIONS=detect_leaks=1 "$B/tests_exp20_pack_san" | tee "$E/results/tests_pack_san.txt"
echo '[hashes]'
sha256sum "$E/qoi_plus_yuv.h" "$E/qoi_420_iface.h" "$E/exp20_plugin.c" "$E/qoi_420_pack.h" "$E/exp20_pack_plugin.c" "$E/tests_exp20.c" "$E/tests_exp20_pack.c" "$B/plugins/exp20qoi444.so" "$B/plugins/exp20pack2x2.so" "$B/plugins/qoy_e2e.so" "$B/plugins/exp19yuv.so" "$B/perf_driver" > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"
echo '[build complete]'