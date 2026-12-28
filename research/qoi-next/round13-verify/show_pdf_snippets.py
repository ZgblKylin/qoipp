import json, sys, re
d = json.load(open(sys.argv[1], encoding='utf-8'))
keys = ['Rice', 'q << k', 'u=(q', 'q<<k', 'REF17', 'INDEX2', 'bucket', '49152', '头长', 'RUN 组', '组末', 'left', 'A4', '594.96']
for pg in d['page_data']:
    print('===== PAGE', pg['page'], '=====')
    t = pg['text']
    for key in ['Rice', 'REF17', 'INDEX2', 'bucket', '49152', '头长', 'left']:
        for m in re.finditer(re.escape(key), t):
            a=max(0,m.start()-160); b=min(len(t), m.end()+260)
            print('--', key, '--', repr(t[a:b]))
            break
