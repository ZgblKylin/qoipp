import csv,json
rate={x['item']:x for x in csv.DictReader(open('bin/qoi-next-research/review-rate10/rate.csv'))}
act={x['id']:x for x in csv.DictReader(open('bin/qoi-next-research/round11-verify/qoy_actual.csv'))}
o={x['item']:x for x in csv.DictReader(open('bin/qoi-next-research/round11-verify/oracle11.csv'))}
for c in ['qoy4','qoy3','qoyAbytes']:
    m=[k for k in rate if int(rate[k][c])!=int(o[k][c])]
    print('oracle vs rate',c,'mismatches',len(m))
m4=[k for k in rate if int(rate[k]['qoy4'])!=int(act[k]['qoy4_actual'])]
m3old=[k for k in rate if rate[k]['group']=='old45' and int(rate[k]['qoy3'])!=int(act[k]['qoy3_actual'])]
m3new=[k for k in rate if rate[k]['group']!='old45' and int(rate[k]['qoy3'])!=int(act[k]['qoy3_actual'])]
print('rate qoy4 vs upstream actual: mismatches',len(m4))
print('rate qoy3 vs upstream actual old45: mismatches',len(m3old),'new74:',len(m3new))
print('old45 qoy4 sum rate',sum(int(rate[k]['qoy4']) for k in rate if rate[k]['group']=='old45'),'actual',sum(int(act[k]['qoy4_actual']) for k in rate if rate[k]['group']=='old45'))
print('new74 qoy4 sum actual',sum(int(act[k]['qoy4_actual']) for k in rate if rate[k]['group']!='old45'),'rate',sum(int(rate[k]['qoy4']) for k in rate if rate[k]['group']!='old45'))
print('new74 qoy3 actual sum',sum(int(act[k]['qoy3_actual']) for k in rate if rate[k]['group']!='old45'),'estimated',sum(int(rate[k]['qoy3']) for k in rate if rate[k]['group']!='old45'))
diffs=[(int(rate[k]['qoy3'])-int(act[k]['qoy3_actual'])) for k in rate if rate[k]['group']!='old45']
print('new74 qoy3 estimate diff stats: min',min(diffs),'max',max(diffs),'pos',sum(1 for d in diffs if d>0),'neg',sum(1 for d in diffs if d<0),'zero',sum(1 for d in diffs if d==0))
print('qoy3 actual total all',sum(int(act[k]['qoy3_actual']) for k in rate),'qoy4 actual total all',sum(int(act[k]['qoy4_actual']) for k in rate))
print('rate totals qoy4',sum(int(v['qoy4']) for v in rate.values()),'qoy3',sum(int(v['qoy3']) for v in rate.values()),'qoyAbytes',sum(int(v['qoyAbytes']) for v in rate.values()))
# show biggest new74 underestimates/overestimates
dd=sorted(((int(act[k]['qoy3_actual'])-int(rate[k]['qoy3']),k) for k in rate if rate[k]['group']!='old45'))
print('largest actual-estimate',dd[-5:],'largest estimate-actual',dd[:5])
json.dump({'rate_qoy4_vs_upstream_mismatches':len(m4),'rate_qoy3_vs_upstream_old45_mismatches':len(m3old),'rate_qoy3_vs_upstream_new74_mismatches':len(m3new),'new74_qoy3_estimate_minus_actual':{'min':min(diffs),'max':max(diffs),'pos':sum(1 for d in diffs if d>0),'neg':sum(1 for d in diffs if d<0),'zero':sum(1 for d in diffs if d==0)},'actual_qoy4_total':sum(int(act[k]['qoy4_actual']) for k in rate),'actual_qoy3_total':sum(int(act[k]['qoy3_actual']) for k in rate),'rate_qoy4_total':sum(int(v['qoy4']) for v in rate.values()),'rate_qoy3_total':sum(int(v['qoy3']) for v in rate.values())},open('research/qoi-next/round11-verify/qoy_actual_check.json','w'),indent=1)