#!/usr/bin/env bash
# Build c99ref21_core: strict C99 tests, ASan/UBSan, aarch64 cross + QEMU run, plugins, driver, yuvbench, line audit.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/c99ref21_core
B=bin/qoi-next-research/build-c99ref21-core
P=research/qoi-next/perf14
E19=research/qoi-next/exp19_rgb
LOG=$E/results/logs
mkdir -p "$B" "$B/ref19" "$LOG"
CC=${CC:-gcc}
STRICT='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror'
echo "[build] root=$ROOT cc=$($CC --version | head -1)"
printf '#define QOI_UNIFIED_IMPLEMENTATION\n#include "qoi_unified.h"\nint main(void) { return 0; }\n' > "$B/tu.c"
$CC $STRICT -I$E "$B/tu.c" -o "$B/tu"
$CC $STRICT -I$E "$E/tests/tests_qpu.c" -o "$B/tests"
$CC -std=c99 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -I$E "$E/tests/tests_qpu.c" -o "$B/tests_san"
echo "[build] strict C99 tests OK"
"$B/tests" | tee "$LOG/tests_o2.log" | tail -1
"$B/tests_san" | tee "$LOG/tests_san.log" | tail -1
if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
  aarch64-linux-gnu-gcc $STRICT -I$E -c "$B/tu.c" -o "$B/tu_a64.o"
  aarch64-linux-gnu-gcc $STRICT -I$E -c "$E/tests/tests_qpu.c" -o "$B/tests_a64.o"
  aarch64-linux-gnu-gcc $STRICT -static -I$E "$E/tests/tests_qpu.c" -o "$B/tests_a64"
  timeout 300 env QEMU_CPU=cortex-a76 "$B/tests_a64" | tee "$LOG/tests_a64_qemu.log" | tail -1
  echo "[build] aarch64 strict compile + QEMU run OK ($(aarch64-linux-gnu-gcc --version | head -1))" | tee "$LOG/aarch64.log"
else
  echo "[build] aarch64-linux-gnu-gcc not found" | tee "$LOG/aarch64.log"
fi
cp "$E19/qoi_plus.h" "$B/ref19/qoi_plus.h"
cp "$E19/qoi_plus_plugin.c" "$B/ref19/qoi_plus_plugin.c"
$CC -O2 -fPIC -shared -I$P/plugins -Ithird_party "$P/plugins/perf_qoi_plugin.c" -o "$B/qoi_c.so"
$CC $STRICT -fPIC -shared -I"$B/ref19" -I$P/plugins -DP14_NAME='"qoi_plus19"' "$B/ref19/qoi_plus_plugin.c" -o "$B/qoi_plus19.so"
$CC $STRICT -fPIC -shared -I$E -I$P/plugins -DP14_NAME='"qpu21"' "$E/qpu_plugin.c" -o "$B/qpu21.so"
g++ -O2 -std=c++14 -I$P "$P/perf_driver.cpp" -ldl -o "$B/driver"
$CC $STRICT -I$E -Ithird_party "$E/tests/yuvbench.c" -o "$B/yuvbench"
echo "[build] plugins + perf14 driver + yuvbench OK"
sha256sum "$E/qoi_unified.h" "$E/qoi_unified_core.h" "$E/qpu_plugin.c" \
          "$E/tests/tests_qpu.c" "$E/tests/yuvbench.c" "$E/build.sh" "$E/bench.py" "$E/count_lines.py" \
          "$E19/qoi_plus.h" > "$LOG/sha256.txt"
python3 -B "$E/count_lines.py" | tee "$LOG/count_lines.txt"
echo "[build] done"
