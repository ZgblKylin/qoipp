#!/usr/bin/env python3
"""gate15: current gap list from EXISTING data only (no new timing)."""
import csv, json, statistics, sys
from collections import defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
G = ROOT / 'research/qoi-next/gate15'
RES = G / 'results'
P14 = ROOT / 'research/qoi-next/perf14'
RES.mkdir(parents=True, exist_ok=True)

def read_csv(p):
    with open(p, encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f))

def load_raw_medians(suite):
    p = P14 / 'results' / 'raw_samples' / (suite + '.csv')
    rows = read_csv(p)
    d = defaultdict(list)
    for r in rows:
        if r['mode'] == 'public': d[(r['label'], r['op'])].append(float(r['mbps']))
    return {k: statistics.median(v) for k, v in d.items()}, {k: len(v) for k, v in d.items()}

def strict_sizes(suite, cand_label, up_label):
    rows = read_csv(P14 / 'results' / 'stream_sizes' / (suite + '.csv'))
    by = defaultdict(dict)
    for r in rows: by[r['label']][r['item']] = int(r['stream_bytes'])
    items = sorted(set(by[cand_label]) & set(by[up_label]))
    wins = [i for i in items if by[cand_label][i] < by[up_label][i]]
    ties = [i for i in items if by[cand_label][i] == by[up_label][i]]
    losses = [i for i in items if by[cand_label][i] > by[up_label][i]]
    fails = [{'item': i, 'candidate_bytes': by[cand_label][i], 'upstream_bytes': by[up_label][i],
              'delta': by[cand_label][i] - by[up_label][i]} for i in losses + ties]
    return {
        'suite': suite, 'candidate_label': cand_label, 'upstream_label': up_label,
        'items': len(items), 'wins': len(wins), 'ties': len(ties), 'losses': len(losses),
        'candidate_total_bytes': sum(by[cand_label][i] for i in items),
        'upstream_total_bytes': sum(by[up_label][i] for i in items),
        'strict_wins': wins, 'failures': fails,
        'failure_total_delta_bytes': sum(f['delta'] for f in fails),
    }

def main():
    out = {'schema': 'qoi-next-gate15-current-gap-v1', 'note': 'Existing data only; no gate15 timing performed. Reused from perf14, review-rate14, round13/14-alpha, round14-newdata.', 'overall': [], 'overall_reference_approx': [], 'sizes': {}, 'lz4': [], 'alpha': {}, 'notes': []}

    # 1) overall engineering (qn_pruned) vs upstream, full public, from review-rate14/check.py recomputation
    audit = read_csv(ROOT / 'bin/qoi-next-research/review-rate14/full_audit.csv')
    for r in audit:
        out['overall'].append({
            'layout': r['suite'].replace('_full', ''), 'op': r['op'], 'candidate': 'engineering qn_pruned (perf14)',
            'upstream': r['upstream'], 'rounds': int(r['pairs']),
            'throughput_ratio_median': float(r['qn_throughput_over_upstream']),
            'time_ratio_candidate_over_upstream': float(r['qn_time_over_upstream']),
            'time_cut_pct_needed_to_tie': float(r['time_cut_pct_to_tie']),
            'status': 'FAIL (ratio < 1)', 'source': 'bin/qoi-next-research/review-rate14/full_audit.csv',
        })
    # 2) reference c99ref14 (qn_merged) full public vs upstream, same-window medians (approx; unpaired)
    for suite, up, layout in [('ref_rgba_full', 'qoi_c', 'rgba32'), ('ref_yuva_full', 'qoy_e2e', 'yuva420p')]:
        med, cnt = load_raw_medians(suite)
        # upstream comes from the same-window full suite (same run, different suite/seed)
        main_suite = 'rgba_full' if layout == 'rgba32' else 'yuva_full'
        upmed, upcnt = load_raw_medians(main_suite)
        for op in ('encode', 'decode'):
            a = med.get(('qn_merged', op)); b = upmed.get((up, op))
            if a and b:
                out['overall_reference_approx'].append({
                    'layout': layout, 'op': op, 'candidate': 'formal-reference-baseline c99ref14 qn_merged (perf14 Window B)',
                    'upstream': up, 'candidate_median_mbps': round(a, 3), 'upstream_median_mbps': round(b, 3),
                    'throughput_ratio_of_medians': round(a / b, 4),
                    'time_cut_pct_needed_to_tie': round((1 - a / b) * 100, 2),
                    'paired': False, 'status': 'FAIL (ratio < 1; same-window cross-suite medians, not paired)',
                    'source': 'perf14/results/raw_samples/%s.csv and %s.csv' % (suite, main_suite),
                })
    out['notes'].append('Reference c99ref14 full RGB24 and I420 timing was NOT measured in perf14 Window B (only RGBA/YUVA ref full); full RGB/I420 reference ratio is UNMEASURED.')
    out['notes'].append('Engineering qn_pruned full ratios above are from paired same-suite public data (perf14 Window B / review-rate14 full_audit).')

    # 3) per-stream sizes (engineering qn_pruned bytes == qn_base == c99ref14 qn_merged on these full sets; RGBA/YUVA ref same bytes)
    specs = [('rgb_full', 'qn_pruned', 'qoi_c', 'rgb24'), ('rgba_full', 'qn_pruned', 'qoi_c', 'rgba32'),
             ('i420_full', 'qn_pruned', 'qoy_e2e', 'i420'), ('yuva_full', 'qn_pruned', 'qoy_e2e', 'yuva420p')]
    for suite, cand, up, layout in specs:
        s = strict_sizes(suite, cand, up)
        s['layout'] = layout
        out['sizes'][layout] = s
    # 4) holdouts (separate)
    hold = {}
    nd = json.load(open(ROOT / 'research/qoi-next/round14-newdata/results/r14n_codec_summary.json', encoding='utf-8'))
    hold['newdata14_rgba'] = {'items': nd['items'], 'candidate': 'c99ref14 qn_merged (round14-newdata)', 'upstream': 'qoi_c', 'wins': nd['rgba_wins'], 'ties': nd['rgba_ties'], 'losses': nd['rgba_losses'], 'candidate_total_bytes': nd['rgba24_total_bytes'], 'upstream_total_bytes': nd['qoi_total_bytes'], 'strict_failures': nd['strict_failures']['rgba'], 'source': 'research/qoi-next/round14-newdata/results/r14n_codec_summary.json'}
    hold['newdata14_yuva'] = {'items': nd['items'], 'candidate': 'c99ref14 qn_merged (round14-newdata)', 'upstream': 'qoy_e2e QOY4', 'wins': nd['yuva_wins'], 'ties': nd['yuva_ties'], 'losses': nd['yuva_losses'], 'candidate_total_bytes': nd['yuva15_total_bytes'], 'upstream_total_bytes': nd['qoy4_total_bytes'], 'qoy3_reference_bytes': nd['qoy3_total_bytes'], 'strict_failures': nd['strict_failures']['yuva'], 'source': 'research/qoi-next/round14-newdata/results/r14n_codec_summary.json'}
    # BearSheet: use recorded actual streams
    alpha_items = read_csv(ROOT / 'research/qoi-next/round14-alpha/results/items_summary.csv')
    bear = next(r for r in alpha_items if r['id'] == 'r13n00')
    hold['bear_rgba'] = {'items': 1, 'candidate': 'RGBA24 0x24 (copy799/c99ref14 family)', 'upstream': 'qoi_c', 'wins': 1 if int(bear['rgba24_bytes']) < int(bear['qoi_bytes']) else 0, 'ties': 0, 'losses': 0 if int(bear['rgba24_bytes']) < int(bear['qoi_bytes']) else 1, 'candidate_bytes': int(bear['rgba24_bytes']), 'upstream_bytes': int(bear['qoi_bytes']), 'delta': int(bear['rgba24_bytes']) - int(bear['qoi_bytes']), 'strict_failure': int(bear['rgba24_bytes']) >= int(bear['qoi_bytes']), 'source': 'research/qoi-next/round14-alpha/results/items_summary.csv'}
    hold['bear_i420'] = {'items': 1, 'candidate': 'I420 (c99ref14 family, perf14 verify: qn_base stream 203,325 B)', 'upstream': 'qoy_e2e QOY3', 'candidate_bytes': 203325, 'upstream_bytes': 170480, 'delta': 203325 - 170480, 'strict_failure': 203325 >= 170480, 'source': 'perf14 verify_items.csv qn_base stream_bytes + build-alpha14/qoy/r13n00.qoy3 size 170,480'}
    hold['bear_yuva'] = {'items': 1, 'candidate': 'YUVA15 0x15', 'upstream': 'qoy_e2e QOY4', 'candidate_bytes': int(bear['yuva15_bytes']), 'upstream_bytes': int(bear['qoy4_bytes']), 'delta': int(bear['yuva15_bytes']) - int(bear['qoy4_bytes']), 'strict_failure': int(bear['yuva15_bytes']) >= int(bear['qoy4_bytes']), 'source': 'research/qoi-next/round14-alpha/results/items_summary.csv'}
    out['sizes_holdouts'] = hold

    # 5) LZ4 long-term record (perf14 full public paired)
    pw = read_csv(P14 / 'results' / 'pairwise.csv')
    for r in pw:
        if r['a'] == 'lz4_fast' and r['b'] == 'qn_pruned' and r['a_mode'] == 'public' and r['b_mode'] == 'public' and r['kind'] == 'full':
            out['lz4'].append({'suite': r['suite'], 'op': r['op'], 'lz4_over_qn_pruned_median_ratio': round(float(r['median_ratio']), 4), 'ci95': [round(float(r['ci95_low']), 4), round(float(r['ci95_high']), 4)], 'rounds': int(r['rounds']), 'note': 'LZ4 independent long-term record only; NOT gate criterion', 'source': 'perf14/results/pairwise.csv'})

    # 6) alpha current evidence
    out['alpha'] = {
        'full_sets': 'c99ref14 roundtrip 646/646 real-material streams (old four layouts) and 646/646 derived new layouts verified (verify14); RGBA 148 / YUVA 119 complete-set raw round-trips pass; YUVA alpha is full-resolution W*H plane (spec), unchanged in this round.',
        'hidden_color': 'round14-alpha: hidden RGB contribution to size gap is 0; hidden RGB preserved in raw/QOI/candidate roundtrips; RGBA at A==0 hidden RGB bytes retained (newdata14 hidden_rgb_preserved_all=true).',
        'newdata14': '8 items: alpha-zero pixels total 20,720,861 of 40,861,702 total pixels; hidden nonzero RGB pixels 20,685,573; hidden RGB preserved all 8 items (round14-newdata summary).',
        'status': 'No alpha regression known in existing data; explicit gate15 alpha audit to run with final candidates.',
        'source': 'research/qoi-next/c99ref14/REPORT.md, research/qoi-next/round14-alpha/REPORT.md, research/qoi-next/round14-newdata/REPORT.md',
    }
    out['categories'] = {'status': 'UNMEASURED', 'note': 'No category-level timing exists in perf14/review-rate14/review-ablation14. The 30 fixed category suites are preregistered in PREREGISTRATION.json and must be measured in the GA window; no current category pass/fail is claimed.'}
    out['reference_budget'] = {'c99ref14': {'counted_lines': 799, 'physical_lines': 848, 'budget': 800, 'sha256': 'fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f', 'status': 'within budget (historical baseline)'}, 'c99ref15': {'status': 'PENDING; measured/checked at GA'}}

    (RES / 'current_gap.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    # csv rows for quick reading
    rows = []
    for r in out['overall']:
        rows.append({'kind': 'overall_engineering', 'layout': r['layout'], 'cell': r['op'], 'candidate': r['candidate'], 'upstream': r['upstream'], 'rounds': r['rounds'], 'ratio': r['throughput_ratio_median'], 'time_ratio': r['time_ratio_candidate_over_upstream'], 'time_cut_pct': r['time_cut_pct_needed_to_tie'], 'status': r['status']})
    for r in out['overall_reference_approx']:
        rows.append({'kind': 'overall_reference_approx', 'layout': r['layout'], 'cell': r['op'], 'candidate': r['candidate'], 'upstream': r['upstream'], 'rounds': 0, 'ratio': r['throughput_ratio_of_medians'], 'time_ratio': round(1 / r['throughput_ratio_of_medians'], 3), 'time_cut_pct': r['time_cut_pct_needed_to_tie'], 'status': r['status']})
    for r in out['lz4']:
        rows.append({'kind': 'lz4_record', 'layout': r['suite'], 'cell': r['op'], 'candidate': 'lz4_fast (future)', 'upstream': 'qn_pruned', 'rounds': r['rounds'], 'ratio': r['lz4_over_qn_pruned_median_ratio'], 'time_ratio': '', 'time_cut_pct': '', 'status': 'not gate'})
    with open(RES / 'current_gap.csv', 'w', encoding='utf-8', newline='') as f:
        w = csv.DictWriter(f, fieldnames=['kind', 'layout', 'cell', 'candidate', 'upstream', 'rounds', 'ratio', 'time_ratio', 'time_cut_pct', 'status'])
        w.writeheader(); w.writerows(rows)
    print('overall engineering:', [(r['layout'], r['op'], r['throughput_ratio_median']) for r in out['overall']])
    print('reference approx:', [(r['layout'], r['op'], r['throughput_ratio_of_medians']) for r in out['overall_reference_approx']])
    for layout, s in out['sizes'].items():
        print(f'sizes {layout}: {s["wins"]}/{s["items"]} wins, failures={[(f["item"], f["delta"]) for f in s["failures"]]}')
    for k, v in hold.items():
        print('holdout', k, {kk: vv for kk, vv in v.items() if kk not in ('source',)})
    print('LZ4 records:', len(out['lz4']))
    return 0

if __name__ == '__main__':
    sys.exit(main())
