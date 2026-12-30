import json, sys
mine=json.load(open(sys.argv[1]))
auth=json.load(open(sys.argv[2]))
def strip(d):
    if isinstance(d,dict): return {k:strip(v) for k,v in d.items() if k not in ('harness',)}
    if isinstance(d,list): return [strip(x) for x in d]
    return d
sm,sa=strip(mine),strip(auth)
print('keys_equal:', set(mine)==set(auth))
print('mine_ok:', mine.get('ok'), 'auth_ok:', auth.get('ok'))
for k in mine:
    if k=='harness': continue
    if k not in auth: print('EXTRA key', k); continue
    if mine[k]!=auth[k]:
        print('DIFF key', k)
        if isinstance(mine[k],dict) and isinstance(auth[k],dict):
            for kk in mine[k]:
                if mine[k].get(kk)!=auth[k].get(kk):
                    print('  subdiff', kk, str(mine[k].get(kk))[:200], 'vs', str(auth[k].get(kk))[:200])
        else:
            print('  mine', str(mine[k])[:400]); print('  auth', str(auth[k])[:400])
print('equal_except_harness:', sm==sa)
for k in ('encode','handcraft','fuzz','descriptor_flags'):
    v=mine.get(k)
    if isinstance(v,dict): print(k, {kk:(len(vv) if isinstance(vv,list) else vv) for kk,vv in v.items() if not isinstance(vv,dict)})
print('fuzz_errors:', mine.get('fuzz',{}).get('errors'))
print('handcraft counts:', {kk:(len(vv) if isinstance(vv,list) else vv) for kk,vv in mine.get('handcraft',{}).items()})