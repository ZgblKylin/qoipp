#!/bin/bash
# EX15 experiment build (WSL x86-64, scalar, no -march=native). Run from worktree root.
set -eo pipefail
ROOT=$(pwd)
B=bin/qoi-next-research/build-exp15
P=research/qoi-next/perf14
E=research/qoi-next/exp15
mkdir -p "$B/inc/ex15" "$B/inc/ex15_nosplit" "$B/inc/ex15_norow" "$B/inc/ex15_nolong" "$B/inc/ex15_plain" "$B/inc/pruned" "$B/inc/combined" "$B/inc/ref"
cp "$E/ex15.h" "$B/inc/ex15/"
cp "$E/ex15.h" "$B/inc/ex15_nosplit/"
cp "$E/ex15.h" "$B/inc/ex15_norow/"
cp "$E/ex15.h" "$B/inc/ex15_nolong/"
cp "$E/ex15.h" "$B/inc/ex15_plain/"
cp bin/qoi-next-research/review-rate14/pruned/qoi_next.h "$B/inc/pruned/"
cp bin/qoi-next-research/review-rate14/combined/qoi_next.h "$B/inc/combined/"
cp research/qoi-next/c99ref14/qoi_next.h "$B/inc/ref/"
g++ -O2 -std=c++14 "$P/perf_driver.cpp" -ldl -o "$B/driver"
CF="-std=c99 -O2 -Wall -Wextra -fPIC -shared"
gcc -std=c99 -O2 -Wall -Wextra -Werror -I "$E" "$E/tests_ex15.c" -o "$B/tests_ex15"
gcc $CF -I "$B/inc/ex15" -I "$P/plugins" -DEX15_NAME='"ex15"' "$E/ex15_plugin.c" -o "$B/ex15.so"
gcc $CF -I "$B/inc/ex15" -I "$P/plugins" -DEX15_COUNTERS -DEX15_NAME='"ex15_count"' "$E/ex15_plugin.c" -o "$B/ex15_count.so"
gcc $CF -I "$B/inc/ex15_nosplit" -I "$P/plugins" -DEX15_SPLIT=0 -DEX15_NAME='"ex15_nosplit"' "$E/ex15_plugin.c" -o "$B/ex15_nosplit.so"
gcc $CF -I "$B/inc/ex15_norow" -I "$P/plugins" -DEX15_ROWFAST=0 -DEX15_NAME='"ex15_norow"' "$E/ex15_plugin.c" -o "$B/ex15_norow.so"
gcc $CF -I "$B/inc/ex15_nolong" -I "$P/plugins" -DEX15_LONGZERO=0 -DEX15_NAME='"ex15_nolong"' "$E/ex15_plugin.c" -o "$B/ex15_nolong.so"
gcc $CF -I "$B/inc/ex15_plain" -I "$P/plugins" -DEX15_SPLIT=0 -DEX15_ROWFAST=0 -DEX15_LONGZERO=0 -DEX15_NAME='"ex15_plain"' "$E/ex15_plugin.c" -o "$B/ex15_plain.so"
gcc $CF -I "$B/inc/pruned" -I "$P/plugins" -DP14_NO_INTO -DP14_NAME='"qn_pruned"' "$P/plugins/perf_qn_plugin.c" -o "$B/qn_pruned.so"
gcc $CF -I "$B/inc/combined" -I "$P/plugins" -DP14_NO_INTO -DP14_NAME='"qn_combined"' "$P/plugins/perf_qn_plugin.c" -o "$B/qn_combined.so"
gcc $CF -I "$B/inc/ref" -I "$P/plugins" -DP14_NO_INTO -DP14_NAME='"qn_ref"' "$P/plugins/perf_qn_plugin.c" -o "$B/qn_ref.so"
gcc $CF -I third_party -I "$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/qoy_e2e.so"
"$B/tests_ex15"
ls "$B"/*.so > "$B/plugins.txt"
echo "built $(wc -l < "$B/plugins.txt") plugins, driver, tests"
