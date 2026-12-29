#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../../.." && pwd)
cd "$ROOT"
bash research/qoi-next/exp17_grammar/scripts/build.sh > /tmp/exp17_build.log 2>&1
B=bin/qoi-next-research/build-exp17-grammar
./"$B/tests_v2"
"$B/bench_v2" research/qoi-next/perf14/manifests/new4_i420.tsv /tmp/new4_i420.v2.check.tsv
"$B/bench_ref16" research/qoi-next/perf14/manifests/new4_i420.tsv /tmp/new4_i420.ref16.check.tsv
echo '--- upstream bytes old/new ---'
paste <(cut -f1,11,12 research/qoi-next/exp17_grammar/results/bench/new4_i420.v2.tsv) <(cut -f1,11,12 /tmp/new4_i420.v2.check.tsv)
echo '--- qn bytes old/new ---'
paste <(cut -f1,9 research/qoi-next/exp17_grammar/results/bench/new4_i420.v2.tsv) <(cut -f1,9 /tmp/new4_i420.v2.check.tsv)
sha256sum research/qoi-next/exp17_grammar/qoi_next_v2.h