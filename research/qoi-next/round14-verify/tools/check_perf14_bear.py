import csv, hashlib, json, os, subprocess
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
T = ROOT / 'bin/qoi-next-research/build-verify14/tmp_bear'; T.mkdir(parents=True, exist_ok=True)
bear = json.load(open(ROOT / 'bin/qoi-next-research/review-rate13/bear.json', encoding='utf-8'))
res = {}
for layout, fn, fmt, key in [('rgba','bear_rgba.tsv',1,'rgba'), ('yuva','bear_yuva.tsv',3,'yuva')]:
    r = list(csv.DictReader(open(ROOT / 'research/qoi-next/perf14/manifests' / fn, encoding='utf-8'), delimiter='\t'))[0]
    raw = ROOT / r['raw_path']
    for ref in ['copy799', 'c12']:
        out = T / (key + '.' + ref + '.qnc2')
        p = subprocess.run([str(ROOT / 'bin/qoi-next-research/build-verify14' / ('myref_' + ref)), 'encode', str(fmt), r['width'], r['height'], str(raw), str(out)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        b = out.read_bytes() if out.exists() else b''
        res[key + ':' + ref] = {'rc': p.returncode, 'bytes': len(b), 'sha256': hashlib.sha256(b).hexdigest() if b else None, 'want_bytes': bear[key][0], 'want_sha256': bear[key][1]}
        res[key + ':' + ref]['ok'] = (p.returncode == 0 and len(b) == bear[key][0] and res[key + ':' + ref]['sha256'] == bear[key][1])
        out.unlink(missing_ok=True)
print(json.dumps({k: {kk: vv for kk, vv in v.items() if kk in ('rc','bytes','want_bytes','ok')} for k, v in res.items()}, indent=2))
open(ROOT / 'research/qoi-next/round14-verify/results/perf14_bear_hash_check.json', 'w', encoding='utf-8').write(json.dumps(res, indent=2) + '\n')