#!/usr/bin/env python3
import subprocess, os, csv, glob
tool='bin/qoi-next-research/round10-verify/build/alpha9_tool_ref'
out=[]
def run(args):
    p=subprocess.run([tool]+args,stdout=subprocess.DEVNULL,stderr=subprocess.PIPE)
    return p.returncode
rgba=sorted(glob.glob('bin/qoi-next-research/build-rgba10/streams/rgba10/*.qna9v2-rgba'))
yuva=sorted(glob.glob('bin/qoi-next-research/build-yuva10/streams/*/*.qna9v2-yuva'))
acc=0
for p in rgba:
    rc=run(['decode','--layout','rgba32','--stream',p,'--out','bin/qoi-next-research/round10-verify/tmp/_o.raw'])
    out.append(('v1_decoder_rejects_v2_rgba',os.path.basename(p),rc,rc!=0)); acc+=rc!=0
for p in yuva:
    rc=run(['decode','--layout','yuva420p','--stream',p,'--out','bin/qoi-next-research/round10-verify/tmp/_o.raw'])
    out.append(('v1_decoder_rejects_v2_yuva',os.path.basename(p),rc,rc!=0)); acc+=rc!=0
rc=run(['decode','--layout','rgba32','--stream','bin/qoi-next-research/round10-verify/tmp/v1_rgba_tail_c0.qna9-v1','--out','bin/qoi-next-research/round10-verify/tmp/_o.raw'])
out.append(('v1_decoder_rejects_v1_tail_0xC0', 'v1_rgba_tail_c0.qna9-v1', rc, rc!=0));
p=subprocess.run([tool,'decode','--layout','rgba32','--stream','bin/qoi-next-research/round10-verify/tmp/v1_rgba_valid_literal.qna9-v1','--out','bin/qoi-next-research/round10-verify/tmp/v1_dec.raw','--expect','bin/qoi-next-research/round10-verify/tmp/v1_expect.raw'],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
out.append(('v1_decoder_accepts_crafted_valid_v1_stream','v1_rgba_valid_literal.qna9-v1',p.returncode,p.returncode==0 and 'expect_match":true' in p.stdout))
with open('research/qoi-next/round10-verify/results/external_old_decoder_checks.csv','w',newline='') as f:
    w=csv.writer(f); w.writerow(['check','stream','exit_code','pass']); w.writerows(out)
print('total',len(out),'pass',sum(1 for x in out if x[3]))
print('fails',[x for x in out if not x[3]][:5])