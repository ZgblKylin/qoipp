#!/usr/bin/env bash
# alpha-rgba12 (task-65): reproduce actual-stream verification and cost attribution.
# Reads restored round11 raw read-only; writes only ignored build-alpha-rgba12 and
# research/qoi-next/alpha-rgba12/results.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../../.." && pwd)"
cd "$ROOT"
bash research/qoi-next/alpha-rgba12/scripts/run_encode.sh
bash research/qoi-next/alpha-rgba12/scripts/run_upstream.sh
python3 research/qoi-next/alpha-rgba12/scripts/analyze_rgba12.py
R=research/qoi-next/alpha-rgba12/results
E=bin/qoi-next-research/build-alpha-rgba12/logs/environment.txt
{ echo "task=task-65 alpha-rgba12"; echo "commit=$(git rev-parse HEAD 2>/dev/null || echo unknown)"; echo "branch=$(git rev-parse --abbrev-ref HEAD 2>/dev/null || echo unknown)"; echo "date_utc=$(date -u +%Y-%m-%dT%H:%M:%SZ)"; echo "uname=$(uname -srmo)"; echo -n "g++="; g++ --version | head -1; echo -n "python="; python3 --version; echo "tool_sha256=$(sha256sum bin/qoi-next-research/build-alpha-rgba12/bin/rgba11_tool | cut -d" " -f1)"; } > "$R/environment.txt"
echo "environment: $R/environment.txt"
echo done
