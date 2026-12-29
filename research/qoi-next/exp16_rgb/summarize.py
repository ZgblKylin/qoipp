import json, os, collections
E='research/qoi-next/exp16_rgb/results'
def load(n):
    p=f'{E}/{n}'
    return json.load(open(p)) if os.path.exists(p) else None
def cell(d):
    if not d: return 'n/a'
    return f"{d['total']} ({d['wins']}/{d['wins']+d['ties']+d['worse_count']}, {d['vs_qoi_delta']:+d}, {d['vs_qoi_pct']:+.2f}%)"
src = [('b1','bytes_b1.json',['ex16rgb','ex16rgb_notrans','ex16rgb_nopal','qoi_c']),
       ('b2def','bytes_b2.json',['ex16rgb','ex16rgb_b2','qoi_c']),
       ('maskg0','bytes_g0.json',['ex16rgb_b2_g0','qoi_c']),
       ('fin','bytes_final.json',['ex16rgb_b2r','ex16rgb_b2r_g0','ex16rgb_b2r_notrans','qoi_c']),
       ('final2','bytes_final2.json',['ex16rgb_final','qoi_c'])]
man = ['rgb_full59','rgba_full148','bear_rgba','new4_rgba','rgb_strat','rgba_strat']
data={}
for tag,fn,labs in src:
    d=load(fn)
    if not d: continue
    for m in man:
        if m not in d['manifests']: continue
        for lab in labs:
            x=d['manifests'][m]['labels'].get(lab)
            if x: data[(m,lab)]=x
print('%-14s %-22s %s' % ('manifest','label','total (wins/items, vs_qoi_delta, pct)'))
for m in man:
    for lab in ['ex16rgb','ex16rgb_notrans','ex16rgb_nopal','ex16rgb_b2','ex16rgb_b2_g0','ex16rgb_b2r','ex16rgb_b2r_g0','ex16rgb_b2r_notrans','ex16rgb_final','qoi_c']:
        if (m,lab) in data: print('%-14s %-22s %s' % (m,lab,cell(data[(m,lab)])))
print()
print('=== timing ===')
for tag,fn in [('screen1','timing_screen1.json'),('screen2','timing_screen2.json'),('screen4','timing_screen4.json')]:
    d=load(fn)
    if not d: continue
    for m,mr in d['manifests'].items():
        for lab,ops in mr['labels'].items():
            for op,o in ops.items():
                extra = f" R_mbps={o['ratio_vs_qoi_mbps_median_paired']:.3f}" if o.get('ratio_vs_qoi_mbps_median_paired') is not None else ''
                print(f"{tag:8s} {m:12s} {lab:20s} {op:6s} MB/s={o['mbps_median']:8.2f} instr/B={o['instr_per_B_median']:6.2f} cyc/B={o['cycles_per_B_median']:5.2f}{extra}")
print()
print('=== transform comparison (B1 / B2R notrans) ===')
for m in ['rgb_full59','rgba_full148','rgb_strat','rgba_strat']:
    for a,b in [('ex16rgb','ex16rgb_notrans'),('ex16rgb_b2r','ex16rgb_b2r_notrans')]:
        if (m,a) in data and (m,b) in data:
            print(m, a, data[(m,a)]['total'], 'vs', b, data[(m,b)]['total'], 'delta', data[(m,b)]['total']-data[(m,a)]['total'])

# line counts and hashes
import hashlib
for f in ['ex16_rgb.h','ex16_rgb_plugin.c','tests_ex16_rgb.c','real_check.c','mode_stats.c','qoi_stats.c','bench.py','build.sh','check.sh']:
    p=f'research/qoi-next/exp16_rgb/{f}'
    raw=open(p,'rb').read(); lines=raw.decode().splitlines()
    nb=sum(1 for l in lines if l.strip() and not l.strip().startswith(('/*','*','//','#')))
    print(f'{f:22s} physical={len(lines):5d} nonblank_noncomment_no_preproc={nb:5d} sha256={hashlib.sha256(raw).hexdigest()[:16]}')
