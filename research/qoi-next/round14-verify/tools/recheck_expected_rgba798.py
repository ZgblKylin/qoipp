import csv, hashlib, json, os, subprocess, concurrent.futures, time
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify/results'
T = ROOT / 'bin/qoi-next-research/build-verify14/tmp_expected'
T.mkdir(parents=True, exist_ok=True)
exp = json.load(open(ROOT / 'research/qoi-next/perf14/results/expected_full.json', encoding='utf-8'))['rgba_full148']
rows = list(csv.DictReader(open(ROOT / 'research/qoi-next/perf14/manifests/rgba_full148.tsv', encoding='utf-8'), delimiter='\t'))
def one(r):
    iid = r['id']; raw = ROOT / r['raw_path']; out = T / (iid + '.qnc2')
    p = subprocess.run([str(ROOT / 'bin/qoi-next-research/build-verify14/myref_c12'), 'encode', '1', r['width'], r['height'], str(raw), str(out)], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if p.returncode != 0: return (iid, None, None, 'encode rc=%d %s' % (p.returncode, p.stderr.strip()))
    b = out.read_bytes(); h = hashlib.sha256(b).hexdigest(); out.unlink()
    return (iid, len(b), h, None)
t0 = time.time(); fails = []; checked = 0
with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
    for iid, nb, hx, err in ex.map(one, rows):
        e = exp[iid]; checked += 1
        if err: fails.append((iid, err)); continue
        if nb != e['798_bytes'] or hx != e['798_sha256']: fails.append((iid, 'mismatch', nb, hx, e['798_bytes'], e['798_sha256']))
res = {'checked': checked, 'fails': fails[:20], 'n_fail': len(fails), 'elapsed_s': round(time.time()-t0, 1), 'method': 'independent myref_c12 encode vs perf14 expected_full 798 entries, all 148 RGBA full148 items'}
(V / 'perf14_expected_rgba798_recheck.json').write_text(json.dumps(res, indent=2) + '\n', encoding='utf-8')
print(json.dumps({k: res[k] for k in ('checked','n_fail','elapsed_s')}, indent=2))
if fails: print(fails[:5])