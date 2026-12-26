#!/usr/bin/env python3
# Build the verify11 item manifest from review-rate10/rate.csv labels and raw item tables.
# Only metadata is read here; no rate.ps1 code is executed or copied.
import csv, os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
def main():
    rate = csv.DictReader(open(os.path.join(ROOT, 'bin/qoi-next-research/review-rate10/rate.csv'), newline=''))
    old = {}
    for r in csv.DictReader(open(os.path.join(ROOT, 'research/qoi-next/alpha9/items_alpha9.tsv'), newline=''), delimiter='\t'):
        old[r['id']] = r
    out = []
    for r in rate:
        i = r['item']
        if r['group'] == 'old45':
            o = old[i]
            rgba = o['rgba32']; yuva = o['yuva420p']
            assert int(o['width']) == int(r['w']) and int(o['height']) == int(r['h']), i
        else:
            d = 'bin/qoi-next-research/build-round10-newdata/raw/' + i
            rgba = d + '/rgba32.raw'; yuva = d + '/yuva420p.raw'
        assert os.path.isfile(os.path.join(ROOT, rgba)), rgba
        assert os.path.isfile(os.path.join(ROOT, yuva)), yuva
        out.append([i, r['group'], r['w'], r['h'], rgba, yuva])
    outp = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'bin/qoi-next-research/round11-verify/items.tsv')
    os.makedirs(os.path.dirname(outp), exist_ok=True)
    with open(outp, 'w', newline='') as f:
        w = csv.writer(f, delimiter='\t', lineterminator='\n')
        w.writerow(['id','group','w','h','rgba32','yuva420p'])
        w.writerows(out)
    print('wrote', outp, len(out))
if __name__ == '__main__': main()