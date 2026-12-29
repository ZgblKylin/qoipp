#!/usr/bin/env bash
# gate15 build: driver + upstream + reference/engineering plugins into ignored build-gate15 only.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/../../.." && pwd)
cd "$ROOT"
G=research/qoi-next/gate15
P=research/qoi-next/perf14
B=bin/qoi-next-research/build-gate15
mkdir -p "$B/plugins" "$B/logs" "$B/verify" "$B/final"
LOG="$B/logs/build.log"
: > "$LOG"
exec > >(tee -a "$LOG") 2>&1
echo "gate15 build $(date -Iseconds)"
echo "gcc: $(gcc --version | head -1)"
echo "g++: $(g++ --version | head -1)"
echo "ROOT=$ROOT"

# Candidate selection (frozen policy).
if [ -n "${QN_REF_DIR:-}" ]; then REF_DIR="$QN_REF_DIR"; REF_LABEL="${QN_REF_LABEL:-ref}";
elif [ -f research/qoi-next/c99ref15/qoi_next.h ]; then REF_DIR=research/qoi-next/c99ref15; REF_LABEL=ref15;
else REF_DIR=research/qoi-next/c99ref14; REF_LABEL=ref14_fallback; fi
if [ -n "${QN_ENG_DIR:-}" ]; then ENG_DIR="$QN_ENG_DIR"; ENG_LABEL="${QN_ENG_LABEL:-eng15}";
else ENG_DIR=research/qoi-next/eng15; ENG_LABEL=eng15; fi
if [ ! -f "$REF_DIR/qoi_next.h" ]; then echo "missing reference header: $REF_DIR/qoi_next.h"; exit 2; fi
HAVE_ENG=1
if [ ! -f "$ENG_DIR/qoi_next.h" ]; then
  if [ "${ALLOW_MISSING_ENG:-0}" = "1" ]; then HAVE_ENG=0; echo "[warn] engineering header missing; building without $ENG_LABEL (verification smoke only, NOT a gate run)";
  else echo "missing engineering header: $ENG_DIR/qoi_next.h"; exit 2; fi
fi
REF_SHA=$(sha256sum "$REF_DIR/qoi_next.h" | cut -d' ' -f1)
ENG_SHA=""
if [ "$HAVE_ENG" = "1" ]; then ENG_SHA=$(sha256sum "$ENG_DIR/qoi_next.h" | cut -d' ' -f1); fi
if [ -n "${EXPECTED_REF_SHA:-}" ] && [ "$EXPECTED_REF_SHA" != "$REF_SHA" ]; then echo "EXPECTED_REF_SHA mismatch: $EXPECTED_REF_SHA != $REF_SHA"; exit 3; fi
if [ -n "${EXPECTED_ENG_SHA:-}" ] && [ "$ENG_SHA" != "$EXPECTED_ENG_SHA" ]; then echo "EXPECTED_ENG_SHA mismatch: $EXPECTED_ENG_SHA != $ENG_SHA"; exit 3; fi
echo "reference: $REF_DIR label=$REF_LABEL sha=$REF_SHA"
echo "engineering: $ENG_DIR label=$ENG_LABEL sha=${ENG_SHA:-MISSING} have=$HAVE_ENG"

echo '[driver]'
g++ -O2 -std=c++14 -Wall -Wextra -I"$P" "$P/perf_driver.cpp" -ldl -o "$B/perf_driver"
echo '[alpha_stats]'
gcc -O2 -std=c99 -Wall -Wextra "$G/alpha_stats.c" -o "$B/alpha_stats"

QNFLAGS='-O2 -std=c99 -Wall -Wextra -Wshadow -fPIC -shared'
build_qn() {
    local label="$1" inc="$2"
    gcc $QNFLAGS -I"$inc" -I"$P/plugins" -DP14_NO_INTO -DP14_NAME="\"$label\"" -DP14_INFO="\"gate15 public-API bench plugin $label\"" "$P/plugins/perf_qn_plugin.c" -o "$B/plugins/$label.so"
}
echo '[reference plugin]'
build_qn "$REF_LABEL" "$REF_DIR"
if [ "$HAVE_ENG" = "1" ]; then echo '[engineering plugin]'; build_qn "$ENG_LABEL" "$ENG_DIR"; fi
echo '[upstream QOI/QOY/LZ4 plugins]'
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" "$P/plugins/perf_qoi_plugin.c" -o "$B/plugins/qoi_c.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -Ithird_party -I"$P/plugins" -DP14_QOY_E2E=1 "$P/plugins/perf_qoy_plugin.c" -o "$B/plugins/qoy_e2e.so"
gcc -O2 -std=c99 -Wall -Wextra -fPIC -shared -I"$P/plugins" "$P/plugins/perf_lz4_plugin.c" -llz4 -o "$B/plugins/lz4_fast.so"
echo '[flag probes]'
gcc -O2 -std=c99 -Wall -Wextra -I"$REF_DIR" "$G/flag_probe.c" -o "$B/flag_probe_$REF_LABEL"
if [ "$HAVE_ENG" = "1" ]; then gcc -O2 -std=c99 -Wall -Wextra -I"$ENG_DIR" "$G/flag_probe.c" -o "$B/flag_probe_$ENG_LABEL"; fi

echo '[hashes]'
{ sha256sum "$REF_DIR/qoi_next.h" "third_party/qoi.h" "third_party/qoy.h" "$P/perf_driver.cpp" "$P/plugins"/*.c "$P/plugins/perf_plugin.h" "$B"/plugins/*.so "$B/perf_driver" "$B/alpha_stats"; if [ "$HAVE_ENG" = "1" ]; then sha256sum "$ENG_DIR/qoi_next.h"; fi; } > "$B/build_sha256.txt"
cat "$B/build_sha256.txt"

python3 - "$REF_DIR" "$REF_LABEL" "$REF_SHA" "$ENG_DIR" "$ENG_LABEL" "$ENG_SHA" "$HAVE_ENG" <<'PY'
import json, sys, datetime, hashlib, subprocess
from pathlib import Path
root = Path.cwd(); b = root / 'bin/qoi-next-research/build-gate15'
ref_dir, ref_label, ref_sha, eng_dir, eng_label, eng_sha, have_eng = sys.argv[1:8]
def sha(p):
    return hashlib.sha256(Path(p).read_bytes()).hexdigest()
info = {
 'schema': 'qoi-next-gate15-build-info-v1',
 'built_at': datetime.datetime.now().astimezone().isoformat(timespec='seconds'),
 'note': 'BUILD ONLY. This is NOT a gate result. Final timing requires lead GO + quiet window.',
 'reference': {'dir': ref_dir, 'label': ref_label, 'sha256': ref_sha, 'budget_counted_lines': 800},
 'engineering': {'dir': eng_dir, 'label': eng_label, 'sha256': eng_sha, 'available': have_eng == '1', 'budget_counted_lines': None},
 'upstream': {'qoi_c': {'header': 'third_party/qoi.h', 'sha256': sha('third_party/qoi.h')}, 'qoy_e2e': {'header': 'third_party/qoy.h', 'sha256': sha('third_party/qoy.h')}, 'lz4_fast': {'note': 'system liblz4, independent record only'}},
 'driver': {'source': 'research/qoi-next/perf14/perf_driver.cpp', 'sha256': sha('research/qoi-next/perf14/perf_driver.cpp'), 'binary': 'bin/qoi-next-research/build-gate15/perf_driver'},
 'plugin_sources': {p: sha('research/qoi-next/perf14/plugins/' + p) for p in ['perf_qn_plugin.c', 'perf_qoi_plugin.c', 'perf_qoy_plugin.c', 'perf_lz4_plugin.c', 'perf_plugin.h']},
 'plugins': {p.name: sha(p) for p in sorted((b / 'plugins').glob('*.so'))},
 'flag_probes': {p.name: sha(p) for p in sorted(b.glob('flag_probe_*'))},
 'cflags': 'driver g++ -O2 -std=c++14; plugins gcc -O2 -std=c99; no -march=native, no SIMD; public API only',
 'toolchain': {'gcc': subprocess.check_output(['gcc','--version'], text=True).splitlines()[0], 'g++': subprocess.check_output(['g++','--version'], text=True).splitlines()[0]},
}
out = root / 'research/qoi-next/gate15/results/build_info.json'
out.write_text(json.dumps(info, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
print('wrote', out)
PY
echo '[build complete]'
