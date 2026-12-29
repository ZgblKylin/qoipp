import json
d=json.load(open('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc3-spec16/crosscheck_results.json'))
for k in ['task','formats','encoded_cases','handcraft_cases','total_cases','errors','handcraft_valid','handcraft_invalid','ok']:
    v=d.get(k)
    if isinstance(v,list): print(k, len(v), v[:5])
    else: print(k, v)
print('counts keys', list(d.get('counts',{}).keys())[:30])
print('stats keys', list(d.get('stats',{}).keys())[:30])
print('stats:', json.dumps(d.get('stats',{}), ensure_ascii=False)[:800])