#!/usr/bin/env python3
# Independent line census and provenance comparison for round14 verification.
import hashlib, json, sys
from pathlib import Path
ROOT = Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
def strip_comments(text):
    out=[]; i=0; n=len(text); block=False; quote=None
    while i<n:
        c=text[i]; nx=text[i+1] if i+1<n else ''
        if block:
            if c=='*' and nx=='/': block=False; i+=2; continue
            if c=='\n': out.append('\n')
            i+=1; continue
        if quote:
            out.append(c)
            if c=='\\' and i+1<n: out.append(text[i+1]); i+=2; continue
            if c==quote: quote=None
            i+=1; continue
        if c=='/' and nx=='/':
            while i<n and text[i]!='\n': i+=1
            continue
        if c=='/' and nx=='*': block=True; i+=2; continue
        if c in ('"', "'"): quote=c; out.append(c); i+=1; continue
        out.append(c); i+=1
    return ''.join(out)
def census(path, markers):
    raw=Path(path).read_text(encoding='utf-8')
    lines=raw.split('\n')
    stripped=strip_comments(raw).split('\n')
    assert len(lines)==len(stripped)
    flags=[bool(l.strip()) for l in stripped]
    bounds=[0]
    for name,m in markers[1:]:
        idx=next(i for i,l in enumerate(lines) if m in l)
        bounds.append(idx)
    bounds.append(len(lines))
    mods={markers[k][0]: sum(flags[bounds[k]:bounds[k+1]]) for k in range(len(markers))}
    return ({'physical': len(lines), 'physical_wc_lines': raw.count('\n'), 'counted': sum(flags), 'modules': mods},
            [l.rstrip() for l,f in zip(stripped,flags) if f], raw)
MARK=[('api_declarations',''),('bit_crc_buffers','typedef struct { uint8_t *p;'),('color_rgb_rgba','/* ---- shared sample transforms and color state'),('planar_flags7_rowrun','/* ---- I420 / YUVA420P: one flags7 plane codec'),('qnc2_container_api','/* ---- QNC2 container: header, ULEB128, CRC tail')]
cand=ROOT/'research/qoi-next/c99ref14/qoi_next.h'
src=ROOT/'bin/qoi-next-research/review-rate13/proto/qoi_next.h'
cc,cl,_=census(cand,MARK); sc,sl,_=census(src,MARK)
h=lambda p: hashlib.sha256(p.read_bytes()).hexdigest()
res={'candidate_sha256':h(cand),'candidate_bytes':cand.stat().st_size,'candidate_census':cc,
     'review13_sha256':h(src),'review13_bytes':src.stat().st_size,'review13_census':sc,
     'code_lines_identical':cl==sl,'candidate_code_lines_sha256':hashlib.sha256('\n'.join(cl).encode()).hexdigest(),
     'source_code_lines_sha256':hashlib.sha256('\n'.join(sl).encode()).hexdigest(),
     'candidate_code_line_count':len(cl),'source_code_line_count':len(sl)}
print(json.dumps(res,indent=2,ensure_ascii=False))
Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round14-verify/results/census.json').write_text(json.dumps(res,indent=2)+'\n',encoding='utf-8')
