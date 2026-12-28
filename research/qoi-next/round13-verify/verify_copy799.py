#!/usr/bin/env python3
"""verify13: independent copy799 verification (not reusing implementer tests)."""
import argparse, csv, hashlib, json, os, shutil, struct, subprocess as sp, sys
from pathlib import Path

ROOT = Path.cwd()
OUT = ROOT / 'bin/qoi-next-research/round13-verify/copy799'
OUT.mkdir(parents=True, exist_ok=True)
BASE_DIR = ROOT / 'research/qoi-next/c99ref12'

def sha_bytes(b): return hashlib.sha256(b).hexdigest()
def sha_file(p): return sha_bytes(Path(p).read_bytes())
def rows(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as f:
        yield from csv.DictReader(f, delimiter=delim)

def compile_tool(src, hdr_dir, exe, extra=()):
    cmd = ['gcc','-std=c99','-O2','-Wall','-Wextra','-Wpedantic','-Wshadow','-Werror',
           '-I', str(hdr_dir), str(src), '-o', str(exe)] + list(extra)
    r = sp.run(cmd, capture_output=True, text=True)
    (OUT/(exe.name + '.build.log')).write_text(' '.join(cmd)+'\n'+r.stdout+r.stderr, encoding='utf-8')
    if r.returncode: raise SystemExit('compile failed: '+exe.name+'\n'+r.stderr)
    return ' '.join(cmd)

def load_manifest():
    items = {}
    # old45 (+ old74?) from rgba11 comparison b8: 119 rows = old45 + 74
    for r in rows(ROOT/'research/qoi-next/rgba11/results/comparison.csv'):
        if r.get('profile') != 'b8': continue
        items[r['item']] = dict(item=r['item'], group='old144',
            sub=r['group3'], width=int(r['width']), height=int(r['height']), qoi=int(r['qoi4_bytes']),
            base=int(r['actual_bytes']), baseSHA=r['stream_sha256'], src='rgba11b8')
    # old45 raw paths come from alpha9 tsv; verify presence
    old45 = {}
    for r in rows(ROOT/'research/qoi-next/alpha9/items_alpha9.tsv', '\t'):
        old45[r['id']] = dict(width=int(r['width']), height=int(r['height']), raw=r['rgba32'])
    for it in items.values():
        if it['sub'] == 'old45':
            o = old45.get(it['item'])
            if not o: raise SystemExit('missing old45 raw mapping '+it['item'])
            it['raw'] = o['raw']
        else:
            it['raw'] = f"bin/qoi-next-research/build-round10-newdata/raw/{it['item']}/rgba32.raw"
    for r in rows(ROOT/'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv'):
        items[r['id']] = dict(item=r['id'], group='old144', sub='new25', width=int(r['width']), height=int(r['height']),
            qoi=int(r['qoi_bytes']), base=int(r['rgba11_0x24_bytes']), baseSHA=r['rgba11_0x24_stream_sha256'],
            raw=f"bin/qoi-next-research/build-round11-newdata/raw/{r['id']}/rgba32.raw", src='r11')
    for r in rows(ROOT/'research/qoi-next/round12-newdata/results/r12_candidates_actual.csv'):
        items[r['id']] = dict(item=r['id'], group='new4', sub='new4', width=int(r['width']), height=int(r['height']),
            qoi=int(r['qoi_bytes']), base=int(r['rgba11_0x24_bytes']), baseSHA=r['rgba11_0x24_stream_sha256'],
            raw=f"bin/qoi-next-research/build-round12-newdata/raw/{r['id']}/rgba32.raw", src='r12')
    return items

QOI_SRC = r'''#define QOI_IMPLEMENTATION
#include "qoi.h"
#include <stdio.h>
#include <stdlib.h>
int main(int ac, char **av) {
  FILE *f; long n; unsigned char *p, *q; qoi_desc d; int sz;
  if (ac < 4) return 2;
  f=fopen(av[1], "rb");
  if(!f) return 3;
  fseek(f,0,SEEK_END); n=ftell(f); rewind(f); p=(unsigned char*)malloc((size_t)n);
  if(!p || fread(p,1,(size_t)n,f)!=(size_t)n) return 4;
  fclose(f);
  d.width=(unsigned)strtoul(av[2],0,10); d.height=(unsigned)strtoul(av[3],0,10);
  d.channels=4; d.colorspace=QOI_SRGB;
  q=qoi_encode(p,&d,&sz); if(!q) return 5;
  printf("size=%d sha=", sz); { unsigned h=2166136261u; for(int i=0;i<sz;i++){h^=q[i];h*=16777619u;} printf("%08x\n",h); }
  return 0;
}'''

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--candidate-dir', default='research/qoi-next/copy799')
    ap.add_argument('--skip-encode', action='store_true')
    args = ap.parse_args()
    cand_dir = (ROOT/args.candidate_dir).resolve()
    print('baseline:', BASE_DIR, 'candidate:', cand_dir, flush=True)
    assert (BASE_DIR/'qoi_next.h').exists() and (cand_dir/'qoi_next.h').exists()
    # snapshot sources for provenance
    (OUT/'build_info.json').write_text(json.dumps({
        'baseline_header_sha256': sha_file(BASE_DIR/'qoi_next.h'),
        'candidate_header_sha256': sha_file(cand_dir/'qoi_next.h'),
        'baseline_qnref_sha256': sha_file(BASE_DIR/'qnref.c'),
        'candidate_qnref_sha256': sha_file(cand_dir/'qnref.c') if (cand_dir/'qnref.c').exists() else None,
        'gcc': sp.check_output(['gcc','--version'],text=True).splitlines()[0],
    }, indent=2), encoding='utf-8')
    base_exe, cand_exe = OUT/'base798', OUT/'cand799'
    logs = []
    logs.append(compile_tool(BASE_DIR/'qnref.c', BASE_DIR, base_exe))
    logs.append(compile_tool(cand_dir/'qnref.c', cand_dir, cand_exe))
    qsrc = OUT/'qoi_ref.c'; qsrc.write_text(QOI_SRC, encoding='utf-8')
    logs.append(compile_tool(qsrc, ROOT/'third_party', OUT/'qoi_ref'))
    (OUT/'compile.log').write_text('\n'.join(logs)+'\n', encoding='utf-8')
    items = load_manifest()
    print('manifest items:', len(items), flush=True)
    missing = [it['item'] for it in items.values() if not (ROOT/it['raw']).exists()]
    if missing: raise SystemExit('missing raw: '+repr(missing))
    rawdir = OUT/'work'; rawdir.mkdir(exist_ok=True)
    out = []
    for idx,it in enumerate(sorted(items.values(), key=lambda x:(x['group'],x['item']))):
        rawp = ROOT/it['raw']
        rb = rawp.read_bytes()
        if len(rb) != it['width']*it['height']*4: raise SystemExit('raw size mismatch '+it['item'])
        streambase = rawdir/(it['item']+'.base.qnc')
        streamcand = rawdir/(it['item']+'.copy.qnc')
        rawdec = rawdir/(it['item']+'.dec.raw')
        sp.run([str(base_exe),'encode','rgba',str(it['width']),str(it['height']),str(rawp),str(streambase)],check=True,capture_output=True)
        sp.run([str(cand_exe),'encode','rgba',str(it['width']),str(it['height']),str(rawp),str(streamcand)],check=True,capture_output=True)
        bb = streambase.read_bytes(); cb = streamcand.read_bytes()
        base_sha_ok = sha_bytes(bb) == it['baseSHA'] and len(bb) == it['base']
        # decode candidate stream with the ORIGINAL 798 baseline decoder
        r = sp.run([str(base_exe),'decode',str(streamcand),str(rawdec),'rgba'],capture_output=True,text=True)
        dec_ok = r.returncode == 0 and rawdec.read_bytes() == rb
        # decode baseline stream with candidate decoder too (decoder unchanged check)
        rawdec2 = rawdir/(it['item']+'.dec2.raw')
        r2 = sp.run([str(cand_exe),'decode',str(streambase),str(rawdec2),'rgba'],capture_output=True,text=True)
        dec2_ok = r2.returncode == 0 and rawdec2.read_bytes() == rb
        qr = sp.run([str(OUT/'qoi_ref'),str(rawp),str(it['width']),str(it['height'])],capture_output=True,text=True,check=True)
        qsize = int(qr.stdout.split('size=')[1].split()[0])
        rec = dict(item=it['item'], group=it['group'], sub=it['sub'], width=it['width'], height=it['height'],
            raw_sha256=sha_bytes(rb), qoi=qsize, reported_qoi=it['qoi'], qoi_match=int(qsize==it['qoi']),
            base=len(bb), copy=len(cb), saved=len(bb)-len(cb), delta=len(cb)-qsize,
            base_sha256=sha_bytes(bb), copy_sha256=sha_bytes(cb), reported_base=int(it['base']),
            base_match=int(base_sha_ok), decode_orig798=int(dec_ok), decode_cand798=int(dec2_ok),
            verdict=('win' if len(cb)<qsize else 'tie' if len(cb)==qsize else 'loss'))
        out.append(rec)
        if (idx+1)%25==0: print('done',idx+1,flush=True)
    csvp = OUT/'independent_copy799.csv'
    with open(csvp,'w',newline='',encoding='utf-8') as f:
        w=csv.DictWriter(f,fieldnames=list(out[0].keys())); w.writeheader(); w.writerows(out)
    def summ(sel):
        s=[r for r in out if sel(r)]
        return dict(n=len(s), win=sum(r['verdict']=='win' for r in s), tie=sum(r['verdict']=='tie' for r in s),
            loss=sum(r['verdict']=='loss' for r in s), base=sum(r['base'] for r in s), copy=sum(r['copy'] for r in s),
            saved=sum(r['saved'] for r in s), qoi=sum(r['qoi'] for r in s), delta=sum(r['delta'] for r in s))
    summary = dict(total=summ(lambda r:True), old144=summ(lambda r:r['group']=='old144'), new4=summ(lambda r:r['group']=='new4'),
        qoi_mismatch=[r['item'] for r in out if not r['qoi_match']],
        base_mismatch=[r['item'] for r in out if not r['base_match']],
        decode_failures=[r['item'] for r in out if not r['decode_orig798'] or not r['decode_cand798']],
        r11a10=next(r for r in out if r['item']=='r11a10'), r11a23=next(r for r in out if r['item']=='r11a23'))
    (OUT/'summary.json').write_text(json.dumps(summary,indent=2),encoding='utf-8')
    print(json.dumps(summary,indent=2), flush=True)

if __name__ == '__main__': main()
