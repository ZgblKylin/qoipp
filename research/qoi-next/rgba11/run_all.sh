#!/usr/bin/env bash
# Full RGBA11 reproduction: build -> selftest -> 119-item actual streams -> summarize -> independent file verification -> SHA manifest.
# Run inside WSL/Linux from anywhere. Writes tracked results/ and ignored build-rgba11/ only.
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
SRC="$ROOT/research/qoi-next/rgba11"
OUT="${RGBA11_BUILD_DIR:-$ROOT/bin/qoi-next-research/build-rgba11}"
mkdir -p "$OUT/logs" "$OUT/bin" "$OUT/streams" "$SRC/results"
"$SRC/build.sh" > "$OUT/logs/build.log" 2>&1
cat "$OUT/logs/build.log"
"$OUT/bin/rgba11_test" > "$OUT/logs/test.log" 2>&1
cat "$OUT/logs/test.log"
cp "$OUT/logs/test.log" "$SRC/results/test.log"
python3 - "$SRC/results/test.log" "$SRC/results/test.json" <<'PY'
import json, re, sys
txt = open(sys.argv[1], encoding='utf-8', errors='replace').read()
m = re.search(r'checks=(\d+) failures=(\d+)', txt)
out = dict(checks=int(m.group(1)) if m else None, failures=int(m.group(2)) if m else None,
           pass_=('rgba11_test PASS' in txt), source='build-rgba11/logs/test.log',
           note='C++ self-test; see test.log and REPORT.md for covered cases.')
open(sys.argv[2], 'w', encoding='utf-8').write(json.dumps(out, indent=2) + '\n')
PY
{
  # WSL git may not understand the Windows gitdir path inside a worktree .git file.
  python3 - "$ROOT" <<'PY'
from pathlib import Path
import subprocess, sys
root = Path(sys.argv[1])
def git(*args):
    try:
        return subprocess.check_output(['git', '-C', str(root), *args], text=True, stderr=subprocess.DEVNULL).strip()
    except Exception:
        pass
    try:
        line = (root / '.git').read_text().strip()
        gd = line.split(':', 1)[1].strip()
        if len(gd) > 2 and gd[1] == ':' and gd[0].isalpha():
            gd = '/mnt/' + gd[0].lower() + '/' + gd[3:]
        return subprocess.check_output(['git', '--git-dir', gd, '--work-tree', str(root), *args], text=True, stderr=subprocess.DEVNULL).strip()
    except Exception:
        return ''
print('branch=' + git('branch', '--show-current'))
print('head=' + git('rev-parse', 'HEAD'))
PY
  echo "uname=$(uname -a)"
  "${CXX:-g++}" --version | head -1
  python3 --version
  echo "build_dir=$OUT"
} > "$SRC/results/environment.txt"
python3 "$SRC/summarize_rgba11.py" > "$OUT/logs/corpus.log" 2>&1
tail -3 "$OUT/logs/corpus.log"
python3 "$SRC/verify_actual.py" > "$SRC/results/verify_actual.log" 2>&1
tail -16 "$SRC/results/verify_actual.log"
python3 "$SRC/sha_manifest.py"
echo "[rgba11] run_all complete"
