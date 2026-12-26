#!/usr/bin/env python3
# 第九轮阶段 1：构建 306 条 I420 清单，调用独立估算器（8 组开关），核对 review-rate8/i420.csv 与源数据。
import csv, json, os, subprocess, collections

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
BIN = os.path.join(ROOT, 'bin', 'qoi-next-research', 'round9-verify')
REVIEW = os.path.join(ROOT, 'bin', 'qoi-next-research', 'review-rate8', 'i420.csv')
NAMES = ['base', 'tail', 'tagOnly', 'tailTag', 'rowOnly', 'tailRow', 'tagRow', 'tailTagRow']
REVIEW_COLS = ['base', 'tail', 'tailTag', 'tailTagRow', 'rowOnly', 'tailRow']

def read_csv(p):
    with open(p, newline='', encoding='utf-8-sig') as f: return list(csv.DictReader(f))

def main():
    os.makedirs(BIN, exist_ok=True)
    raws = {}
    for d in ['round6/raw', 'round7/raw', 'round8/raw', 'round8/ui_control/raw']:
        for dirpath, _, files in os.walk(os.path.join(ROOT, 'bin', 'qoi-next-research', 'data', d)):
            for fn in files:
                if fn.endswith('_i420.raw'):
                    key = fn[:-len('_i420.raw')]
                    if key in raws: raise SystemExit('dup raw ' + key)
                    raws[key] = os.path.join(dirpath, fn)
    items = []
    sv = [r for r in read_csv(os.path.join(ROOT, 'research', 'qoi-next', 'round8-verify', 'stream_verify.csv')) if r['kind'] == 'i420']
    for r in sv:
        items.append(dict(source='main', id=r['id'], w=int(r['w']), h=int(r['h']), qoy=int(r['ref']), src_base=int(r['actual_bytes']), src_bits=int(r['payload_bits'])))
    ho = read_csv(os.path.join(ROOT, 'research', 'qoi-next', 'yuv8', 'results', 'round8_holdout.csv'))
    for r in ho:
        items.append(dict(source='holdout', id=r['id'], w=int(r['width']), h=int(r['height']), qoy=int(r['qoy_ref']), src_base=int(r['encoded_bytes']), src_bits=int(r['payload_bits'])))
    ui = read_csv(os.path.join(ROOT, 'research', 'qoi-next', 'ui-control', 'results', 'item_summary.csv'))
    for r in ui:
        items.append(dict(source='ui', id=r['id'], w=1280, h=800, qoy=int(r['qoy_bytes']), src_base=int(r['i420_up_bytes']), src_bits=None))
    mp = os.path.join(BIN, 'manifest_review8.tsv')
    with open(mp, 'w', encoding='utf-8', newline='') as f:
        for it in items:
            key = it['id'][5:] if it['id'].startswith('auto_') else it['id']
            if key not in raws: raise SystemExit('missing raw ' + key)
            f.write('%s\t%s\t%d\t%d\t%s\n' % (it['source'], it['id'], it['w'], it['h'], raws[key]))
    rawout = os.path.join(BIN, 'estimate_review8_raw.csv')
    with open(rawout, 'w', encoding='utf-8', newline='') as fo:
        subprocess.run(['taskset', '-c', '3', os.path.join(BIN, 'estimate_review8_independent'), mp], check=True, stdout=fo)
    est = {r['id']: r for r in read_csv(rawout)}
    if len(est) != 306: raise SystemExit('estimator rows %d' % len(est))
    rev = read_csv(REVIEW); revmap = {r['id']: r for r in rev}
    summary = dict(n_expected=len(items), n_review=len(rev), n_est=len(est),
                   id_order_equal=([it['id'] for it in items] == [r['id'] for r in rev]),
                   missing_in_review=sorted(set(est) - set(revmap)), extra_in_review=sorted(set(revmap) - set(est)))
    col_mismatch = collections.defaultdict(list)
    outrows = []; source_mismatch = []; bits_vs_source = []
    for it in items:
        e = est[it['id']]; rr = revmap[it['id']]
        for col in ['width', 'height']:
            if int(rr[col]) != int(e[col]): col_mismatch[col].append((it['id'], rr[col], e[col]))
        if int(rr['qoy']) != it['qoy']: col_mismatch['qoy'].append((it['id'], rr['qoy'], it['qoy']))
        for col in REVIEW_COLS:
            if int(rr[col]) != int(e[col]): col_mismatch[col].append((it['id'], rr[col], e[col]))
        for tc in ['rawTailBytes', 'tailCodeBits', 'sameRows', 'totalRows']:
            if int(rr[tc]) != int(e[tc]): col_mismatch[tc].append((it['id'], rr[tc], e[tc]))
        if int(e['base']) != it['src_base']: source_mismatch.append((it['id'], 'src_base', e['base'], it['src_base']))
        if int(rr['qoy']) != it['qoy']: source_mismatch.append((it['id'], 'qoy', it['qoy'], rr['qoy']))
        if it['src_bits'] is not None and int(e['baseBits']) != it['src_bits']: bits_vs_source.append((it['id'], e['baseBits'], it['src_bits']))
        for bc in NAMES:
            if int(e[bc]) != 32 + (int(e[bc + 'Bits']) + 7) // 8: source_mismatch.append((it['id'], bc + '_identity', e[bc], e[bc + 'Bits']))
        row = dict(source=it['source'], id=it['id'], width=it['w'], height=it['h'], qoy=it['qoy'])
        for n in NAMES: row[n + 'Bits'] = e[n + 'Bits']; row[n] = e[n]
        row['rawTailBytes'] = e['rawTailBytes']; row['tailCodeBits'] = e['tailCodeBits']; row['sameRows'] = e['sameRows']; row['totalRows'] = e['totalRows']; row['shortTailBlocks'] = e['shortTailBlocks']; row['rawBytes'] = e['rawBytes']
        outrows.append(row)
    with open(os.path.join(HERE, 'estimate_review8.csv'), 'w', encoding='utf-8', newline='') as f:
        wr = csv.DictWriter(f, fieldnames=list(outrows[0].keys())); wr.writeheader(); wr.writerows(outrows)
    with open(os.path.join(HERE, 'review8_column_mismatches.csv'), 'w', encoding='utf-8', newline='') as f:
        wr = csv.writer(f); wr.writerow(['column', 'id', 'review_value', 'independent_value'])
        for col, rows in col_mismatch.items():
            for row in rows: wr.writerow([col] + list(row))
    cross = {}
    ho2 = {r['id']: r for r in read_csv(os.path.join(ROOT, 'research', 'qoi-next', 'round8-holdout', 'results', 'actual_yuv8.csv'))}
    cross['holdout_two_sources_differ'] = [r['id'] for r in ho if r['id'] not in ho2 or int(ho2[r['id']]['qoy_bytes']) != int(r['qoy_ref']) or int(ho2[r['id']]['actual_bytes']) != int(r['encoded_bytes'])]
    uim = {r['id']: r for r in read_csv(os.path.join(ROOT, 'research', 'qoi-next', 'ui-control', 'results', 'i420_metrics.csv'))}
    cross['ui_metrics_base_differ'] = [it['id'] for it in items if it['source'] == 'ui' and int(uim[it['id']]['i420_gh16_up']) != it['src_base']]
    ds = {}
    for src in ['main', 'holdout', 'ui']:
        rr = [r for r in outrows if r['source'] == src]
        d = dict(n=len(rr), qoy=sum(int(r['qoy']) for r in rr))
        for c in REVIEW_COLS + ['tagOnly', 'tagRow']: d['sum_' + c] = sum(int(r[c]) for r in rr)
        for c in REVIEW_COLS: d['wins_' + c] = sum(1 for r in rr if int(r[c]) < int(r['qoy']))
        d['sameRows'] = sum(int(r['sameRows']) for r in rr); d['totalRows'] = sum(int(r['totalRows']) for r in rr)
        d['rawTailBytes'] = sum(int(r['rawTailBytes']) for r in rr); d['tailCodeBits'] = sum(int(r['tailCodeBits']) for r in rr)
        ds[src] = d
    summary['datasets'] = ds
    summary['col_mismatch_counts'] = {k: len(v) for k, v in col_mismatch.items()}
    summary['col_mismatch_details'] = {k: v[:20] for k, v in col_mismatch.items()}
    summary['source_mismatch_count'] = len(source_mismatch); summary['source_mismatch'] = source_mismatch[:50]
    summary['bits_vs_source_mismatch_count'] = len(bits_vs_source); summary['bits_vs_source_mismatch'] = bits_vs_source
    summary['cross'] = cross
    tot = dict(n=306)
    for c in ['qoy'] + NAMES: tot['sum_' + c] = sum(int(r[c]) for r in outrows)
    for c in REVIEW_COLS: tot['wins_' + c] = sum(1 for r in outrows if int(r[c]) < int(r['qoy']))
    summary['total'] = tot
    with open(os.path.join(HERE, 'estimate_review8_summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=1)
    print(json.dumps({k: summary[k] for k in ['n_expected','id_order_equal','missing_in_review','extra_in_review','col_mismatch_counts','source_mismatch_count','bits_vs_source_mismatch_count','cross','datasets','total']}, ensure_ascii=False, indent=1))

if __name__ == '__main__': main()
