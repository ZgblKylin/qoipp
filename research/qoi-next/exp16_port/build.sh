#!/bin/bash
# Build EX15 CRC-ablation variants + tools into ignored build-exp16-port.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp16_port
P=research/qoi-next/perf14
B=bin/qoi-next-research/build-exp16-port
L=$B/logs
mkdir -p "$L"
python3 -B "$E/make_crc_variants.py" > "$L/make_variants.log"
g++ -O2 -std=c++14 "$P/perf_driver.cpp" -ldl -o "$B/driver" 2> "$L/build_driver.log"
for mode in orig none serial slice4 slice8 swar; do
  cp "$ROOT/research/qoi-next/exp15/ex15_plugin.c" "$B/inc/crc_$mode/"
  gcc -std=c99 -O2 -Wall -Wextra -Werror -fPIC -shared -I "$B/inc/crc_$mode" -I "$P/plugins" -DEX15_NAME="\"crc_$mode\"" "$B/inc/crc_$mode/ex15_plugin.c" -o "$B/crc_$mode.so" 2> "$L/compile_crc_$mode.log"
done
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -I "$E" "$E/crc_tests.c" -o "$B/crc_tests" 2> "$L/compile_crc_tests.log"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" "$E/crc_micro.c" -o "$B/crc_micro" 2> "$L/compile_crc_micro.log"
echo "built CRC ablation: 6 EX15 plugins + driver + crc_tests + crc_micro"
ls -la "$B"/crc_*.so "$B/driver" "$B/crc_tests" "$B/crc_micro"