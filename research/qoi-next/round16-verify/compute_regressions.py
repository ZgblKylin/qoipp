import json,os
c15=json.load(open('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref16/results/bytes_summary.json'))
q={r['manifest']:r for r in c15}
base={'i420_full320':618922107,'rgba_full148':40251951,'rgb_full59':373122995,'yuva_full119':21851087}
for k,v in base.items():
    qb=q[k]['qnc3_bytes']; print(k, 'c99ref15_B',v,'qnc3_B',qb,'delta',qb-v,'pct %.3f' % (100.0*(qb-v)/v))