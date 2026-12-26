#!/usr/bin/env python3
# Verify that upstream QOY/QOI streams reconstructed with third_party headers match published SHAs/lengths.
import csv, hashlib, json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
def sha(p):
    h=hashlib.sha256()
    with open(p,'rb') as f:
        for b in iter(lambda:f.read(1<<20), b''): h.update(b)
    return h.hexdigest()
def main():
    rate={r['item']:r for r in csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/review-rate10/rate.csv')))}
    qoy={r['id']:r for r in csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/qoy_actual.csv')))}
    qoi={r['id']:r for r in csv.DictReader(open(os.path.join(ROOT,'bin/qoi-next-research/round11-verify/qoi_recon.csv')))}
    old={r['id']:r for r in csv.DictReader(open(os.path.join(ROOT,'research/qoi-next/alpha9/results/comparison.csv')))}
    up={}
    for r in csv.DictReader(open(os.path.join(ROOT,'research/qoi-next/round10-newdata/results/upstream_baseline.csv'))): up[(r['id'],r['upstream'])]=r['stream_sha256']
    recon=os.path.join(ROOT,'bin/qoi-next-research/round11-verify/recon')
    res={'streams':{}, 'lengths':{}, 'sha256_matches':{}}
    for kind in ['qoi','qoy4','qoy3']:
        shas={i:sha(os.path.join(recon,kind,i+('.qoi' if kind=='qoi' else '.qoy'))) for i in rate}
        res['streams'][kind]={i:shas[i] for i in rate}
        oldcol={'qoi':'qoi_rgba_sha256','qoy4':'qoy4_sha256','qoy3':'qoy3_sha256'}[kind]
        m_old=ok_old=0; bad_old=[]; m_new=ok_new=0; bad_new=[]; covered_new=0
        for i in rate:
            if rate[i]['group']=='old45':
                ref=old[i].get(oldcol,'')
                if ref:
                    covered_new+=1
                    if ref==shas[i]: ok_old+=1; m_old+=1
                    else: bad_old.append(i)
            else:
                ref=up.get((i,kind),'') if kind!='qoy3' else ''
                if ref:
                    covered_new+=1
                    if ref==shas[i]: ok_new+=1; m_new+=1
                    else: bad_new.append(i)
        res['sha256_matches'][kind]={'old45_matched':ok_old,'old45_compared':m_old,'old45_bad':bad_old,'new74_matched':ok_new,'new74_compared':m_new,'new74_bad':bad_new}
    res['lengths']={'qoy4_eq_rate':sum(1 for i in rate if int(qoy[i]['qoy4_actual'])==int(rate[i]['qoy4'])),'qoy3_eq_rate':sum(1 for i in rate if int(qoy[i]['qoy3_actual'])==int(rate[i]['qoy3'])),'qoi_eq_rate':sum(1 for i in rate if int(qoi[i]['qoi_bytes'])==int(rate[i]['qoi4'])),'items':len(rate)}
    with open(os.path.join(ROOT,'research/qoi-next/round11-verify/upstream_reconstruction.json'),'w') as f: json.dump(res,f,indent=1)
    for k in ['qoi','qoy4','qoy3']:
        s=res['sha256_matches'][k]; print(k,'old45 sha',s['old45_matched'],'/',s['old45_compared'],'new74 sha',s['new74_matched'],'/',s['new74_compared'],'bad',s['old45_bad'][:3],s['new74_bad'][:3])
    print('lengths',res['lengths'])
if __name__=='__main__': main()