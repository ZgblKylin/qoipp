#!/usr/bin/env bash
# Build QOI-Plus (exp19 RGB) tests, plugins, perf14 driver and strict/cross checks.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
E=research/qoi-next/exp19_rgb
B=bin/qoi-next-research/build-exp19-rgb
P=research/qoi-next/perf14
E18=research/qoi-next/exp18_rgb
mkdir -p "$B" "$B/ref18"
CC=${CC:-gcc}
STRICT='-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror'
echo "[build] root=$ROOT cc=$($CC --version | head -1)"
printf '#define QOI_PLUS_IMPLEMENTATION\n#include "qoi_plus.h"\nint main(void) { return 0; }\n' > "$B/tu.c"
$CC $STRICT -I$E "$B/tu.c" -o "$B/tu"
$CC $STRICT -DQOI_PLUS_DIFF_G=1 -I$E "$B/tu.c" -o "$B/tu_diffg"
$CC $STRICT -I$E "$E/tests/tests_qoi_plus.c" -o "$B/tests"
$CC $STRICT -DQOI_PLUS_EDGE=1 -I$E "$E/tests/tests_qoi_plus.c" -o "$B/tests_edge"
$CC -std=c99 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -I$E "$E/tests/tests_qoi_plus.c" -o "$B/tests_san"
$CC -std=c99 -O2 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Werror -DQOI_PLUS_EDGE=1 -I$E "$E/tests/tests_qoi_plus.c" -o "$B/tests_san_edge"
echo "[build] tests O2+strict OK"
"$B/tests" | tee "$B/tests_o2.log" | tail -1
"$B/tests_edge" | tee "$B/tests_edge_o2.log" | tail -1
"$B/tests_san" | tee "$B/tests_san.log" | tail -1
"$B/tests_san_edge" | tee "$B/tests_san_edge.log" | tail -1
if command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
  aarch64-linux-gnu-gcc $STRICT -I$E -c "$B/tu.c" -o "$B/tu_a64.o"
  aarch64-linux-gnu-gcc $STRICT -DQOI_PLUS_DIFF_G=1 -I$E -c "$B/tu.c" -o "$B/tu_diffg_a64.o"
  echo "[build] aarch64 strict compile OK ($(aarch64-linux-gnu-gcc --version | head -1))" | tee "$B/aarch64.log"
else
  echo "[build] aarch64-linux-gnu-gcc not found" | tee "$B/aarch64.log"
fi
# Fresh exp18 reference plugin compiled from an unmodified copy inside the ignored build dir.
cp "$E18/qoi_plus.h" "$B/ref18/qoi_plus.h"
cp "$E18/qoi_plus_plugin.c" "$B/ref18/qoi_plus_plugin.c"
$CC -O2 -fPIC -shared -I$P/plugins -Ithird_party "$P/plugins/perf_qoi_plugin.c" -o "$B/qoi_c.so"
$CC $STRICT -fPIC -shared -I$B/ref18 -I$P/plugins -DP14_NAME='"qoi_plus18"' "$B/ref18/qoi_plus_plugin.c" -o "$B/qoi_plus18.so"
$CC $STRICT -fPIC -shared -I$E -I$P/plugins -DP14_NAME='"qoi_plus_avg"' -DQOI_PLUS_EDGE=0 "$E/qoi_plus_plugin.c" -o "$B/qoi_plus_avg.so"
$CC $STRICT -fPIC -shared -I$E -I$P/plugins -DP14_NAME='"qoi_plus_edge"' -DQOI_PLUS_EDGE=1 "$E/qoi_plus_plugin.c" -o "$B/qoi_plus_edge.so"
$CC $STRICT -fPIC -shared -I$E -I$P/plugins -DP14_NAME='"qoi_plus_diffg"' -DQOI_PLUS_DIFF_G=1 "$E/qoi_plus_plugin.c" -o "$B/qoi_plus_diffg.so"
$CC $STRICT -fPIC -shared -I$E -I$P/plugins "$E/qoi_plus_plugin.c" -o "$B/qoi_plus.so"
g++ -O2 -std=c++14 -I$P "$P/perf_driver.cpp" -ldl -o "$B/driver"
echo "[build] plugins + perf_driver OK"
sha256sum "$E/qoi_plus.h" "$E/qoi_plus_plugin.c" "$E/tests/tests_qoi_plus.c" "$E/build.sh" "$E/bench.py" "$E18/qoi_plus.h" > "$B/build_sha256.txt" || true
echo "[build] done"
