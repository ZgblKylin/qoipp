#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
B=bin/qoi-next-research/build-alpha-yuva12
"$B/qoy_actual" "$B/items14.tsv" "$B/qoy_actual14.csv" "$B/recon"
cat "$B/qoy_actual14.csv"
