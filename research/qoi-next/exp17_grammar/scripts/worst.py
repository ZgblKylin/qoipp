import json
d = json.load(open('research/qoi-next/exp17_grammar/results/compare_items.json'))
items = d['items']
for title, key, cond in [('YUVA full losses vs up', 'up', lambda x: x['manifest']=='yuva_full119' and x['v2'] > x['up']),
                         ('I420 losses vs up', 'up', lambda x: x['layout']=='i420' and x['v2'] > x['up']),
                         ('worst vs ref16', 'ref16', lambda x: True)]:
    sel = [x for x in items if cond(x)]
    sel.sort(key=lambda x: -(x['v2'] - x[key]))
    print('==', title, 'count', len(sel))
    for x in sel[:12]:
        print(x['manifest'], x['id'], x['category'], 'raw', x['raw'], 'v2', x['v2'], 'ref16', x['ref16'], 'up', x['up'], 'delta_ref', x['v2']-x['ref16'], 'delta_up', x['v2']-x['up'])
