#!/usr/bin/env python3
"""Verify timing-set input/output paths in both modes (esp. QOY e2e odd dimensions; QOI/LZ4)."""
import csv, json, subprocess as sp, sys, time
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
BREL = B.relative_to(ROOT).as_posix()
RES = P / 'results'
M = 'research/qoi-next/perf14/manifests'
QNC = ['qn_base','qn_common','qn_pruned']
SUITES = {
 'rgb_strat': ('rgb_strat.tsv','rgb', QNC + ['qoi_c','lz4_fast']),
 'rgba_strat': ('rgba_strat.tsv','rgba', QNC + ['qoi_c','lz4_fast']),
 'i420_strat': ('i420_strat.tsv','i420', QNC + ['qoy_core','qoy_e2e','lz4_fast']),
 'yuva_strat': ('yuva_strat.tsv','yuva', QNC + ['qn_nogap','qoy_core','qoy_e2e','lz4_fast']),
}
def rows(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f))
def main():
    out = []; failures = []
    for name, (manifest, fmt, plugins) in SUITES.items():
        run = B / 'verify' / (name + '_timing_plugins'); run.mkdir(parents=True, exist_ok=True)
        cmd = [BREL + '/perf_driver', '--manifest', f'{M}/{manifest}', '--format', fmt]
        for l in plugins: cmd += ['--plugin', f'{BREL}/plugins/{l}.so:{l}']
        cmd += ['--modes','public,prealloc','--samples','0','--verify-out',(run/'verify.csv').relative_to(ROOT).as_posix(),
                '--meta-out',(run/'meta.tsv').relative_to(ROOT).as_posix()]
        t0=time.time()
        with open(run/'driver.log','w') as lf: r=sp.run(cmd,cwd=ROOT,stdout=lf,stderr=lf)
        print(name,'rc',r.returncode,'elapsed',round(time.time()-t0,1),flush=True)
        if r.returncode != 0: failures.append(name+':driver'); continue
        vr = rows(run/'verify.csv')
        for l in plugins:
            rr=[x for x in vr if x['label']==l]
            okpub=all(int(x['own_public_ok'])==1 for x in rr); okpre=all(int(x['own_prealloc_ok'])==1 for x in rr)
            ok=bool(rr) and okpub and okpre
            if not ok: failures.append(name+':'+l)
            out.append({'suite':name,'label':l,'items':len(rr),'stream_bytes':sum(int(x['stream_bytes']) for x in rr),
                        'own_public_ok':int(okpub),'own_prealloc_ok':int(okpre),'ok':int(ok)})
    f=RES/'timing_sets_verify.csv'
    with open(f,'w',encoding='utf-8',newline='\n') as h:
        w=csv.DictWriter(h,fieldnames=list(out[0].keys())); w.writeheader(); w.writerows(out)
    (RES/'timing_sets_verify.json').write_text(json.dumps({'rows':out,'failures':failures},indent=1)+'\n',encoding='utf-8')
    print('failures',failures)
    return 0 if not failures else 1
if __name__=='__main__': sys.exit(main())