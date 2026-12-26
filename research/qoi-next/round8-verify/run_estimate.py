#!/usr/bin/env python3
# 第八轮独立估算复核驱动：构建 manifest、运行 estimate_independent、核对 review-rate7 CSV。
import csv, json, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round8-verify')
DATA = os.path.join(ROOT, 'bin', 'qoi-next-research', 'data')
RATE8 = os.path.join(ROOT, 'research', 'qoi-next', 'rate8', 'results')

def read_csv(path):
    with open(path, newline='', encoding='utf-8-sig') as f:
        return list(csv.DictReader(f))

def raw_map():
    m = {}
    for rd in ('round6', 'round7'):
        base = os.path.join(DATA, rd, 'raw')
        for dirpath, _, files in os.walk(base):
            for fn in files:
                if fn.endswith('.raw'):
                    key = fn[:-4]
                    if key in m: raise SystemExit('duplicate raw key ' + key)
                    m[key] = os.path.join(dirpath, fn)
    return m

def group_of(i):
    for p in ('hscreen', 'hgame', 'hphoto', 'hwin'):
        if i.startswith(p): return p
    if i.startswith('auto_'): return 'auto'
    for p in ('win', 'game', 'photo'):
        if i.startswith(p): return p
    return 'other'

def main():
    raws = raw_map()
    streams = read_csv(os.path.join(RATE8, 'streams.csv'))
    hold = read_csv(os.path.join(RATE8, 'holdout_actual.csv'))
    rgb_items = []
    yuv_items = []
    for r in streams:
        if r['layout'] == 'rgb24':
            rgb_items.append(dict(id=r['item'], w=int(r['width']), h=int(r['height']), ref=int(r['ref']), source='streams', bucket=r['bucket']))
        elif r['layout'] == 'i420':
            yuv_items.append(dict(id=r['item'], w=int(r['width']), h=int(r['height']), ref=int(r['ref']), source='streams', bucket=r['bucket']))
    for r in hold:
        if r['layout'] == 'rgb24':
            rgb_items.append(dict(id=r['id'], w=int(r['width']), h=int(r['height']), ref=int(r['upstream_bytes']), source='holdout', bucket=r['category']))
        elif r['layout'] == 'i420':
            yuv_items.append(dict(id=r['id'], w=int(r['width']), h=int(r['height']), ref=int(r['upstream_bytes']), source='holdout', bucket=r['category']))
    manifest = []
    for it in rgb_items:
        key = it['id'] + '_rgb24'
        if key not in raws: raise SystemExit('missing raw ' + key)
        manifest.append(('rgb', it['id'], it['w'], it['h'], raws[key]))
    for it in yuv_items:
        key = (it['id'][5:] if it['id'].startswith('auto_') else it['id']) + '_i420'
        if key not in raws: raise SystemExit('missing raw ' + key)
        manifest.append(('i420', it['id'], it['w'], it['h'], raws[key]))
    os.makedirs(BIN, exist_ok=True)
    mpath = os.path.join(BIN, 'manifest.tsv')
    with open(mpath, 'w', encoding='utf-8', newline='') as f:
        for row in manifest: f.write('\t'.join(str(x) for x in row) + '\n')
    outpath = os.path.join(BIN, 'estimate_raw_out.csv')
    exe = os.path.join(BIN, 'estimate_independent')
    with open(outpath, 'w', encoding='utf-8', newline='') as fo:
        subprocess.run(['taskset', '-c', '3', exe, mpath], check=True, stdout=fo)

    rgb_header = 'kind,id,w,h,ref_qoi,maskup_bytes,payload_bits,delta_bytes,win,ratio,n_group,n_gw,n_mask,n_up,n_run_blocks,n_run_segments,n_short_tail,tail_bits,gw_bits,mask_bits,up_bits,run_bits'
    yuv_header = 'kind,id,w,h,gh16_bytes,run_bytes,up_bytes,copy_bytes,spanbits_bytes,span_bytes,gh16_bits,run_bits,up_bits,copy_bits,spanbits_bits,n_left_blocks,n_up_blocks,n_copy_blocks,n_zero_blocks,n_short_tails,n_span_blocks'
    with open(outpath, encoding='utf-8') as f:
        out_lines = f.readlines()
    rows_rgb = {}; rows_yuv = {}
    for line in out_lines:
        parts = line.rstrip('\n').split(',')
        if parts[0] == 'rgb':
            d = dict(zip(rgb_header.split(','), parts)); rows_rgb[d['id']] = d
        else:
            d = dict(zip(yuv_header.split(','), parts)); rows_yuv[d['id']] = d


    rgb_user = read_csv(os.path.join(ROOT, 'bin', 'qoi-next-research', 'review-rate7', 'rgb.csv'))
    yuv_user = read_csv(os.path.join(ROOT, 'bin', 'qoi-next-research', 'review-rate7', 'i420.csv'))
    ur = {r['id']: r for r in rgb_user}
    uy = {r['id']: r for r in yuv_user}
    summary = {'rgb': {}, 'i420': {}, 'notes': []}
    # coverage
    summary['rgb']['user_rows'] = len(rgb_user); summary['rgb']['user_unique'] = len(ur)
    summary['i420']['user_rows'] = len(yuv_user); summary['i420']['user_unique'] = len(uy)
    summary['rgb']['expected_ids'] = len(rgb_items); summary['i420']['expected_ids'] = len(yuv_items)
    summary['rgb']['missing_in_user'] = sorted(set(it['id'] for it in rgb_items) - set(ur))
    summary['rgb']['extra_in_user'] = sorted(set(ur) - set(it['id'] for it in rgb_items))
    summary['i420']['missing_in_user'] = sorted(set(it['id'] for it in yuv_items) - set(uy))
    summary['i420']['extra_in_user'] = sorted(set(uy) - set(it['id'] for it in yuv_items))

    # ---- RGB maskUp ----
    out_rgb = []
    mism_mask = []; mism_ref = []; mism_userref = []
    wins = []; loses = []; ties = []
    tot_ref = tot_est = 0; tot_user = 0
    per_group = {}
    for it in rgb_items:
        e = rows_rgb[it['id']]
        u = ur[it['id']]
        est = int(e['maskup_bytes']); ref = int(e['ref_qoi'])
        umask = int(u['maskUp']); uref = int(u['ref'])
        if est != umask: mism_mask.append((it['id'], est, umask))
        if ref != uref: mism_ref.append((it['id'], ref, uref))
        if uref != it['ref']: mism_userref.append((it['id'], uref, it['ref']))
        win = est < ref
        if win: wins.append(it['id'])
        elif est == ref: ties.append(it['id'])
        else: loses.append(it['id'])
        tot_ref += ref; tot_est += est; tot_user += umask
        g = group_of(it['id'])
        pg = per_group.setdefault(g, dict(n=0, wins=0, ref=0, est=0, user=0))
        pg['n'] += 1; pg['wins'] += int(win); pg['ref'] += ref; pg['est'] += est; pg['user'] += umask
        out_rgb.append(dict(id=it['id'], group=g, source=it['source'], bucket=it['bucket'], w=it['w'], h=it['h'],
                            ref=ref, user_ref=uref, est_maskup_bytes=est, user_maskUp=umask,
                            delta_bytes=est - ref, ratio='%.9f' % (est / ref), win=int(win),
                            match_user=int(est == umask), payload_bits=e['payload_bits'],
                            n_group=e['n_group'], n_gw=e['n_gw'], n_mask=e['n_mask'], n_up=e['n_up'],
                            n_run_blocks=e['n_run_blocks'], n_run_segments=e['n_run_segments'],
                            n_short_tail=e['n_short_tail'], gw_bits=e['gw_bits'], mask_bits=e['mask_bits'],
                            up_bits=e['up_bits'], run_bits=e['run_bits']))
    for g, pg in per_group.items():
        pg['ratio'] = pg['est'] / pg['ref'] - 1.0
    summary['rgb'].update(dict(
        mismatches_maskUp=mism_mask, mismatches_ref_qoi=mism_ref, mismatches_userref_vs_rate8=mism_userref,
        wins=len(wins), ties=len(ties), loses=len(loses), loser_ids=loses,
        total_ref=tot_ref, total_est=tot_est, total_user_maskUp=tot_user,
        total_ratio=(tot_est / tot_ref - 1.0), total_delta=tot_est - tot_ref,
        per_group={k: dict(n=v['n'], wins=v['wins'], ref=v['ref'], est=v['est'], ratio=v['ratio']) for k, v in per_group.items()}))
    with open(os.path.join(HERE, 'estimate_rgb.csv'), 'w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=list(out_rgb[0].keys())); wr.writeheader(); wr.writerows(out_rgb)

    # ---- I420 up ----
    out_y = []
    mism_up = []; mism_cols = {c: [] for c in ('gh16', 'run', 'copy', 'spanBits', 'span')}
    mism_yref = []; mism_yuserref = []
    wins = []; loses = []; ties = []
    tot_ref = tot_est = tot_user = 0
    per_group = {}
    for it in yuv_items:
        e = rows_yuv[it['id']]
        u = uy[it['id']]
        est = int(e['up_bytes']); ref = it['ref']
        uup = int(u['up']); uref = int(u['ref'])
        if est != uup: mism_up.append((it['id'], est, uup))
        if ref != uref: mism_yuserref.append((it['id'], ref, uref))
        if uref != ref: mism_yref.append((it['id'], uref, ref))
        for col, key in (('gh16', 'gh16_bytes'), ('run', 'run_bytes'), ('copy', 'copy_bytes'), ('spanBits', 'spanbits_bits'), ('span', 'span_bytes')):
            if int(e[key]) != int(u[col]): mism_cols[col].append((it['id'], int(e[key]), int(u[col])))
        win = est < ref
        if win: wins.append(it['id'])
        elif est == ref: ties.append(it['id'])
        else: loses.append(it['id'])
        tot_ref += ref; tot_est += est; tot_user += uup
        g = group_of(it['id'])
        pg = per_group.setdefault(g, dict(n=0, wins=0, ref=0, est=0, user=0))
        pg['n'] += 1; pg['wins'] += int(win); pg['ref'] += ref; pg['est'] += est; pg['user'] += uup
        out_y.append(dict(id=it['id'], group=g, source=it['source'], bucket=it['bucket'], w=it['w'], h=it['h'],
                          ref=ref, user_ref=uref, est_up_bytes=est, user_up=uup,
                          delta_bytes=est - ref, ratio='%.9f' % (est / ref), win=int(win),
                          match_user=int(est == uup), up_bits=e['up_bits'],
                          gh16_bytes=e['gh16_bytes'], run_bytes=e['run_bytes'], copy_bytes=e['copy_bytes'],
                          spanbits_bytes=e['spanbits_bytes'], span_bytes=e['span_bytes'],
                          n_left_blocks=e['n_left_blocks'], n_up_blocks=e['n_up_blocks'], n_copy_blocks=e['n_copy_blocks'],
                          n_zero_blocks=e['n_zero_blocks'], n_short_tails=e['n_short_tails'], n_span_blocks=e['n_span_blocks']))
    for g, pg in per_group.items():
        pg['ratio'] = pg['est'] / pg['ref'] - 1.0
    summary['i420'].update(dict(
        mismatches_up=mism_up, mismatches_other_cols=mism_cols, mismatches_userref_vs_rate8=mism_yuserref,
        wins=len(wins), ties=len(ties), loses=len(loses), loser_ids=loses,
        total_ref=tot_ref, total_est=tot_est, total_user_up=tot_user,
        total_ratio=(tot_est / tot_ref - 1.0), total_delta=tot_est - tot_ref,
        per_group={k: dict(n=v['n'], wins=v['wins'], ref=v['ref'], est=v['est'], ratio=v['ratio']) for k, v in per_group.items()}))
    with open(os.path.join(HERE, 'estimate_i420.csv'), 'w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=list(out_y[0].keys())); wr.writeheader(); wr.writerows(out_y)

    with open(os.path.join(HERE, 'estimate_summary.json'), 'w', encoding='utf-8') as f:
        json.dump(summary, f, ensure_ascii=False, indent=1)
    print(json.dumps(summary, ensure_ascii=False, indent=1))

if __name__ == '__main__':
    main()
