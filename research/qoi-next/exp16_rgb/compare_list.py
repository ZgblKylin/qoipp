import csv, sys, os
B = 'bin/qoi-next-research/build-exp16-rgb'
variant = sys.argv[1]
manifests = sys.argv[2:] or ['rgb_full59','rgba_full148','bear_rgba','new4_rgba','rgb_strat','rgba_strat']
for m in manifests:
    lp = f'{B}/list_{variant}_{m}.txt'
    vp = f'{B}/run_verify_g0/verify_{m}.csv'
    if not os.path.exists(lp): print('missing', lp); continue
    ours = {}
    for line in open(lp):
        if line.startswith('SIZE '):
            _, i, n = line.split(); ours[i] = int(n)
    qoi = {}
    for r in csv.DictReader(open(vp)):
        if r['label'] == 'qoi_c': qoi[r['item']] = int(r['stream_bytes'])
    worse = []; ties = 0; wins = 0; tot = 0; qtot = 0
    for i in sorted(qoi):
        a = ours.get(i); b = qoi[i]; tot += a; qtot += b
        if a < b: wins += 1
        elif a == b: ties += 1
        else: worse.append((b - a, i, a, b))
    worse.sort(reverse=True)
    print(f'== {m}: ours={tot} qoi={qtot} delta={tot-qtot:+d} wins={wins} ties={ties} worse={len(worse)}')
    for d, i, a, b in worse[:40]: print(f'   {i:16s} {a:9d} vs {b:9d}  +{-d} ({100.0*(a-b)/b:.2f}%)')
