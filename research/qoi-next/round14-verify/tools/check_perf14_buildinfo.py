import json, hashlib, os
ROOT = r'E:/Git/qoipp/.agents/worktrees/feat-qoi-next'
bi = json.load(open(ROOT + '/research/qoi-next/perf14/results/build_info.json', encoding='utf-8'))
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def chk(label, path, want, note=''):
    p = os.path.join(ROOT, path)
    ok = os.path.exists(p) and sha(p) == want
    return {'label': label, 'path': path, 'ok': ok, 'note': note}
out = []
for k, v in bi.get('reference_headers', {}).items():
    out.append(chk('ref:' + k, v['path'], v['sha256']))
for k, v in bi.get('probe_headers', {}).items():
    out.append(chk('probe:' + k, v['file'], v['sha256']))
for k, v in bi.get('plugins', {}).items():
    out.append(chk('plugin:' + k, 'bin/qoi-next-research/build-perf14/plugins/' + k + '.so', v['sha256']))
p = os.path.join(ROOT, 'bin/qoi-next-research/build-perf14/perf_driver')
out.append({'label': 'driver', 'path': 'bin/qoi-next-research/build-perf14/perf_driver', 'ok': os.path.exists(p) and sha(p) == bi.get('driver_sha256'), 'note': 'driver_sha256'})
fails = [x for x in out if not x['ok']]
print(json.dumps({'checked': len(out), 'fails': fails}, indent=2))
open(ROOT + '/research/qoi-next/round14-verify/results/perf14_buildinfo_hash_check.json', 'w', encoding='utf-8').write(json.dumps({'checked': len(out), 'fails': fails, 'rows': out}, indent=2) + '\n')