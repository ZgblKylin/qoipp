#!/usr/bin/env python3
"""Derive report tables and paired contrasts from final perf13 measurements."""
import csv, json, math
from collections import OrderedDict, defaultdict
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf13'
RES = P / 'results'
B = ROOT / 'bin/qoi-next-research/build-perf13'

def read_csv(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f))

def read_tsv(p):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f, delimiter='\t'))

timing = read_csv(RES / 'timing_summary.csv')
final_runs = {r['id']: r for r in json.load(open(RES / 'final_runs.json', encoding='utf-8'))}

def row(run_id, label, op):
    for r in timing:
        if r['run_id'] == run_id and r['label'] == label and r['op'] == op:
            return r
    raise KeyError((run_id, label, op))

def f(r, k): return float(r[k])
def i(r, k): return int(r[k])

def ts(r):
    return {'median': f(r,'mbps_median'), 'p10': f(r,'mbps_p10'), 'p90': f(r,'mbps_p90'), 'min': f(r,'mbps_min'),
            'max': f(r,'mbps_max'), 'mean': f(r,'mbps_mean'), 'stdev': f(r,'mbps_stdev'), 'cv_pct': f(r,'mbps_cv_pct'),
            'mad_pct': f(r,'mbps_mad_pct'), 'n': i(r,'n_samples'), 'passes_median': f(r,'passes_median'),
            'elapsed_ms_median': f(r,'elapsed_ms_median'), 'us_per_pass_median': f(r,'us_per_pass_median'),
            'aggregate_mbps': f(r,'aggregate_mbps'), 'paired_ratio_median': float(r['paired_ratio_median']) if r['paired_ratio_median'] else None,
            'paired_ratio_p10': float(r['paired_ratio_p10']) if r['paired_ratio_p10'] else None,
            'paired_ratio_p90': float(r['paired_ratio_p90']) if r['paired_ratio_p90'] else None,
            'paired_delta_pct_median': float(r['paired_delta_pct_median']) if r['paired_delta_pct_median'] else None}

derived = {}
md = []

# ---------------- Q1 ----------------
q1 = []
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    rid = f'q1_{fmt}'
    for op in ('encode','decode'):
        a = row(rid, 'qn798', op); b = row(rid, 'qn873', op)
        q1.append({'layout': fmt, 'op': op, 'raw_bytes': i(a,'raw_bytes_per_pass'),
                   'qn798': ts(a), 'qn873': ts(b),
                   'ratio_873_over_798_median': f(b,'mbps_median') / f(a,'mbps_median'),
                   'paired_ratio_873_over_798': float(b['paired_ratio_median']) if b['paired_ratio_median'] else None,
                   'paired_p10': float(b['paired_ratio_p10']) if b['paired_ratio_p10'] else None,
                   'paired_p90': float(b['paired_ratio_p90']) if b['paired_ratio_p90'] else None,
                   'delta_vs_798_pct_median': (f(b,'mbps_median') / f(a,'mbps_median') - 1) * 100})
derived['q1'] = q1
md += ['### Q1 873 vs 798', '', '|布局|操作|raw B|798 median MB/s|798 p10–p90|798 CV%|873 median MB/s|873 p10–p90|873 CV%|873/798 配对中位(范围)|', '|---|---|---:|---:|---|---:|---:|---|---:|---|']
for x in q1:
    a=x['qn798']; b=x['qn873']
    md.append(f"|{x['layout']}|{x['op']}|{x['raw_bytes']}|{a['median']:.2f}|{a['p10']:.2f}–{a['p90']:.2f}|{a['cv_pct']:.2f}|{b['median']:.2f}|{b['p10']:.2f}–{b['p90']:.2f}|{b['cv_pct']:.2f}|{x['paired_ratio_873_over_798']:.4f} ({x['paired_p10']:.4f}–{x['paired_p90']:.4f})|")
md.append('')

# ---------------- Q2 ----------------
q2_out = {r['label']: r for r in read_csv(RES / 'q2_rgba_ablation_outputs.csv')}
q2_labels = ['v11_formal','v11_noref','v11_noindex2','v11_notab2','v10_rgba10','v10_noref']
q2_timing = {lab: ts(row('q2_rgba_ablation', lab, 'encode')) for lab in q2_labels}
q2 = {'outputs_full144': {lab: {k: q2_out[lab][k] for k in ('layoutflags','tab2','index2','ref17','total_bytes','delta_vs_v11_formal_bytes','delta_pct_vs_v11_formal','aggregate_sha256','note')} for lab in q2_labels},
      'timing_main_rgba': q2_timing}
ref = f(row('q2_rgba_ablation','v11_formal','encode'),'us_per_pass_median')
pairs = [('ref17_0x24','v11_formal','v11_noref'), ('index2_policy_net','v11_formal','v11_noindex2'),
         ('table_maintenance','v11_noindex2','v11_notab2'), ('ref17_0x04','v10_rgba10','v10_noref'),
         ('formal_0x24_vs_0x04','v11_formal','v10_rgba10'), ('notab2_vs_noindex2_same_payload','v11_notab2','v11_noindex2')]
q2_cmp = []
for name, a_lab, b_lab in pairs:
    ta = q2_timing[a_lab]['us_per_pass_median']; tb = q2_timing[b_lab]['us_per_pass_median']
    q2_cmp.append({'comparison': name, 'a': a_lab, 'b': b_lab, 'a_median_mbps': q2_timing[a_lab]['median'], 'b_median_mbps': q2_timing[b_lab]['median'],
                   'a_us': ta, 'b_us': tb, 'delta_us_b_minus_a': tb - ta, 'time_ratio_b_over_a': tb / ta, 'time_delta_pct_b_vs_a': (tb / ta - 1) * 100,
                   'speed_ratio_a_over_b': q2_timing[a_lab]['median'] / q2_timing[b_lab]['median']})
q2['pair_contrasts'] = q2_cmp
derived['q2'] = q2
md += ['### Q2 RGBA 输出（full 144）与编码时间（rgba_main）', '', '|变体|flags|tab2|INDEX2|REF17|full144 字节|相对 formal 字节|相对 formal %|median MB/s|p10–p90|CV%|MAD%|', '|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|']
for lab in q2_labels:
    o=q2_out[lab]; t=q2_timing[lab]
    md.append(f"|{lab}|{o['layoutflags']}|{o['tab2']}|{o['index2']}|{o['ref17']}|{o['total_bytes']}|{o['delta_vs_v11_formal_bytes']}|{float(o['delta_pct_vs_v11_formal']):.6f}|{t['median']:.2f}|{t['p10']:.2f}–{t['p90']:.2f}|{t['cv_pct']:.2f}|{t['mad_pct']:.2f}|")
md += ['', '|对比|a|b|a MB/s|b MB/s|a µs/pass|b µs/pass|Δµs(b-a)|时间比 b/a|速度比 a/b|', '|---|---|---|---:|---:|---:|---:|---:|---:|---:|']
for c in q2_cmp:
    md.append(f"|{c['comparison']}|{c['a']}|{c['b']}|{c['a_median_mbps']:.2f}|{c['b_median_mbps']:.2f}|{c['a_us']:.2f}|{c['b_us']:.2f}|{c['delta_us_b_minus_a']:.2f}|{c['time_ratio_b_over_a']:.4f}|{c['speed_ratio_a_over_b']:.4f}|")
md.append('')

# ---------------- Q3 ----------------
q3_out = {r['label']: r for r in read_csv(RES / 'q3_yuva_gap8_outputs.csv')}
q3_labels = ['v15_formal','v0d_noest','v0d_est']
q3_map = {'v15_formal':'v15','v0d_noest':'v0d_noest','v0d_est':'v0d_est'}
q3_timing = {lab: ts(row('q3_yuva_gap8', lab, 'encode')) for lab in q3_labels}
q3 = {'outputs_full119': {lab: q3_out[q3_map[lab]] for lab in q3_labels}, 'timing_main_yuva': q3_timing}
q3_cmp = []
for name, a_lab, b_lab in [('estimate_only_cost','v0d_est','v0d_noest'), ('formal_0x15_vs_no_est','v15_formal','v0d_noest'), ('emit_plus_selection_net','v15_formal','v0d_est')]:
    ta = q3_timing[a_lab]['us_per_pass_median']; tb = q3_timing[b_lab]['us_per_pass_median']
    q3_cmp.append({'comparison': name, 'a': a_lab, 'b': b_lab, 'a_median_mbps': q3_timing[a_lab]['median'], 'b_median_mbps': q3_timing[b_lab]['median'],
                   'a_us': ta, 'b_us': tb, 'delta_us_b_minus_a': tb - ta, 'time_ratio_b_over_a': tb / ta, 'speed_ratio_a_over_b': q3_timing[a_lab]['median'] / q3_timing[b_lab]['median']})
q3['pair_contrasts'] = q3_cmp
derived['q3'] = q3
md += ['### Q3 gap8 输出（full 119）与编码时间（yuva_main）', '', '|变体|flags|gap8|est-only|full119 字节|相对 0x15 字节|相对 0x15 %|median MB/s|p10–p90|CV%|MAD%|', '|---|---:|---:|---:|---:|---:|---:|---:|---|---:|---:|']
for lab in q3_labels:
    o=q3_out[q3_map[lab]]; t=q3_timing[lab]
    md.append(f"|{lab}|{o['layoutflags']}|{o['gap8']}|{o['est_only']}|{o['total_bytes']}|{o['delta_vs_0x15_bytes']}|{float(o['delta_vs_0x15_pct']):.6f}|{t['median']:.2f}|{t['p10']:.2f}–{t['p90']:.2f}|{t['cv_pct']:.2f}|{t['mad_pct']:.2f}|")
md += ['', '|对比|a|b|a MB/s|b MB/s|a µs/pass|b µs/pass|Δµs(b-a)|时间比 b/a|速度比 a/b|', '|---|---|---|---:|---:|---:|---:|---:|---:|---:|']
for c in q3_cmp:
    md.append(f"|{c['comparison']}|{c['a']}|{c['b']}|{c['a_median_mbps']:.2f}|{c['b_median_mbps']:.2f}|{c['a_us']:.2f}|{c['b_us']:.2f}|{c['delta_us_b_minus_a']:.2f}|{c['time_ratio_b_over_a']:.4f}|{c['speed_ratio_a_over_b']:.4f}|")
md.append('')

# ---------------- Q4 ----------------
q4 = {'encode': [], 'decode': [], 'chunk': []}
for fmt in ('i420','yuva420p'):
    rid=f'q4_enc_{fmt}'
    for lab in ('stream_staged','stream_replay'):
        t=ts(row(rid,lab,'encode')); q4['encode'].append({'layout':fmt,'label':lab,**t})
md += ['### Q4 stream13 编码：staged vs replay', '', '|布局|变体|median MB/s|p10–p90|CV%|MAD%|配对比值/基线|配对 p10–p90|', '|---|---|---:|---|---:|---:|---:|---|']
for x in q4['encode']:
    r=row(f"q4_enc_{x['layout']}",x['label'],'encode')
    md.append(f"|{x['layout']}|{x['label']}|{x['median']:.2f}|{x['p10']:.2f}–{x['p90']:.2f}|{x['cv_pct']:.2f}|{x['mad_pct']:.2f}|{x['paired_ratio_median']:.4f}|{x['paired_ratio_p10']:.4f}–{x['paired_ratio_p90']:.4f}|")
for fmt in ('rgb24','rgba32','i420','yuva420p'):
    rid=f'q4_dec_{fmt}'
    for lab in ('stream_staged','stream_rowsink'):
        t=ts(row(rid,lab,'decode')); q4['decode'].append({'layout':fmt,'label':lab,**t})
md += ['', '### Q4 stream13 解码：WholeRaw vs RowSink', '', '|布局|模式|median MB/s|p10–p90|CV%|MAD%|配对比值/WholeRaw|配对 p10–p90|', '|---|---|---:|---|---:|---:|---:|---|']
for x in q4['decode']:
    md.append(f"|{x['layout']}|{x['label']}|{x['median']:.2f}|{x['p10']:.2f}–{x['p90']:.2f}|{x['cv_pct']:.2f}|{x['mad_pct']:.2f}|{x['paired_ratio_median']:.4f}|{x['paired_ratio_p10']:.4f}–{x['paired_ratio_p90']:.4f}|")
for fmt in ('rgb24','yuva420p'):
    rid=f'q4_chunk_{fmt}'
    for lab in ('stream_staged','stream_chunk64','stream_chunk4096','stream_chunk65536'):
        t=ts(row(rid,lab,'decode')); q4['chunk'].append({'layout':fmt,'label':lab,**t})
md += ['', '### Q4 stream13 feed chunk 开销（解码，WholeRaw）', '', '|布局|feed 方式|median MB/s|p10–p90|CV%|MAD%|配对比值/整块|配对 p10–p90|', '|---|---|---:|---|---:|---:|---:|---|']
for x in q4['chunk']:
    md.append(f"|{x['layout']}|{x['label']}|{x['median']:.2f}|{x['p10']:.2f}–{x['p90']:.2f}|{x['cv_pct']:.2f}|{x['mad_pct']:.2f}|{x['paired_ratio_median']:.4f}|{x['paired_ratio_p10']:.4f}–{x['paired_ratio_p90']:.4f}|")
md.append('')
derived['q4'] = q4

# ---------------- Q5 ----------------
q5_out = {r['label']: r for r in read_csv(RES / 'q5_copy799_outputs.csv')}
q5_timing = {lab: ts(row('q5_copy799', lab, 'encode')) for lab in ('qn798','earlycmp','copy799')}
q5_cmp=[]
for name, a_lab, b_lab in [('extra_prev_row_memcmp_probe','qn798','earlycmp'), ('copy799_policy_total','qn798','copy799'), ('copy799_beyond_earlycmp_probe','earlycmp','copy799')]:
    ta=q5_timing[a_lab]['us_per_pass_median']; tb=q5_timing[b_lab]['us_per_pass_median']
    q5_cmp.append({'comparison':name,'a':a_lab,'b':b_lab,'a_median_mbps':q5_timing[a_lab]['median'],'b_median_mbps':q5_timing[b_lab]['median'],
                   'a_us':ta,'b_us':tb,'delta_us_b_minus_a':tb-ta,'time_ratio_b_over_a':tb/ta,'time_delta_pct_b_over_a':(tb/ta-1)*100,
                   'speed_ratio_a_over_b':q5_timing[a_lab]['median']/q5_timing[b_lab]['median']})
derived['q5'] = {'outputs_full144': q5_out, 'timing_main_rgba': q5_timing, 'pair_contrasts': q5_cmp,
                 'saved_bytes': int(q5_out['qn798']['total_bytes']) - int(q5_out['copy799']['total_bytes']),
                 'saved_pct': 100.0 * (int(q5_out['qn798']['total_bytes']) - int(q5_out['copy799']['total_bytes'])) / int(q5_out['qn798']['total_bytes'])}
md += ['### Q5 copy799 输出（full 144）与编码时间（rgba_main）', '', '|变体|full144 字节|相对 798 字节|median MB/s|p10–p90|CV%|MAD%|配对比值/798|配对 p10–p90|', '|---|---:|---:|---:|---|---:|---:|---:|---|']
for lab in ('qn798','earlycmp','copy799'):
    o=q5_out[lab]; t=q5_timing[lab]
    md.append(f"|{lab}|{o['total_bytes']}|{o['delta_vs_qn798_bytes']}|{t['median']:.2f}|{t['p10']:.2f}–{t['p90']:.2f}|{t['cv_pct']:.2f}|{t['mad_pct']:.2f}|{t['paired_ratio_median']:.4f}|{t['paired_ratio_p10']:.4f}–{t['paired_ratio_p90']:.4f}|")
md += ['', '|对比|a|b|a MB/s|b MB/s|a µs/pass|b µs/pass|Δµs(b-a)|时间比 b/a|Δ时间%|', '|---|---|---|---:|---:|---:|---:|---:|---:|---:|']
for c in q5_cmp:
    md.append(f"|{c['comparison']}|{c['a']}|{c['b']}|{c['a_median_mbps']:.2f}|{c['b_median_mbps']:.2f}|{c['a_us']:.2f}|{c['b_us']:.2f}|{c['delta_us_b_minus_a']:.2f}|{c['time_ratio_b_over_a']:.4f}|{c['time_delta_pct_b_over_a']:.2f}|")
md.append('')

# ---------------- Q6 ----------------
def verify_stream_bytes(run_id):
    fp=B / 'verification' / 'final' / f'{run_id}_verify.csv'
    rows=read_csv(fp); out={}
    for r in rows: out[r['label']]=out.get(r['label'],0)+int(r['stream_bytes'])
    return out
q6={}
md += ['### Q6 主集：码流字节与标量吞吐', '']
for fmt, run_id in (('rgb24','q6_rgb24'),('rgba32','q6_rgba32'),('i420','q6_i420'),('yuva420p','q6_yuva420p')):
    sb=verify_stream_bytes(run_id); labels=[]
    for r in timing:
        if r['run_id']==run_id and r['op']=='encode': labels.append(r['label'])
    entries={}
    for lab in labels:
        entries[lab]={'stream_bytes':sb.get(lab,0),'encode':ts(row(run_id,lab,'encode')),'decode':ts(row(run_id,lab,'decode'))}
    q6[fmt]={'labels':labels,'entries':entries}
    raw_bytes=int(row(run_id,labels[0],'encode')['raw_bytes_per_pass'])
    md += [f'**{fmt}**（main raw={raw_bytes} B）', '', '|实现|码流总字节|encode median MB/s|encode p10–p90|encode CV%|encode/798|decode median MB/s|decode p10–p90|decode CV%|decode/798|', '|---|---:|---:|---|---:|---:|---:|---|---:|---:|']
    for lab in labels:
        e=entries[lab]['encode']; d=entries[lab]['decode']
        md.append(f"|{lab}|{entries[lab]['stream_bytes']}|{e['median']:.2f}|{e['p10']:.2f}–{e['p90']:.2f}|{e['cv_pct']:.2f}|{e['paired_ratio_median']:.4f}|{d['median']:.2f}|{d['p10']:.2f}–{d['p90']:.2f}|{d['cv_pct']:.2f}|{d['paired_ratio_median']:.4f}|")
    md.append('')
derived['q6']=q6

# frames
frames={}
md += ['### Q6 单帧探针：us/frame', '']
for rid in ('frame_rgb_photo','frame_rgb_ui','frame_rgba_sysui','frame_i420_auto4k','frame_yuva_sysui'):
    meta=final_runs[rid]; man=read_tsv(P / 'manifests' / meta['manifest'])[0]; sb=verify_stream_bytes(rid)
    labels=[r['label'] for r in timing if r['run_id']==rid and r['op']=='encode']
    entries={lab:{'encode':ts(row(rid,lab,'encode')),'decode':ts(row(rid,lab,'decode')),'stream_bytes':sb.get(lab,0)} for lab in labels}
    frames[rid]={'manifest':meta['manifest'],'item':man['id'],'layout':meta['format'],'width':int(man['width']),'height':int(man['height']),'raw_bytes':int(man['raw_bytes']),'entries':entries}
    md += [f"**{rid}**: {man['id']} {meta['format']} {man['width']}x{man['height']} raw={man['raw_bytes']} B", '', '|实现|码流 B|encode µs/frame|encode MB/s|encode/798|decode µs/frame|decode MB/s|decode/798|', '|---|---:|---:|---:|---:|---:|---:|---:|']
    for lab in labels:
        e=entries[lab]['encode']; d=entries[lab]['decode']
        md.append(f"|{lab}|{entries[lab]['stream_bytes']}|{e['us_per_pass_median']:.1f}|{e['median']:.2f}|{e['paired_ratio_median']:.4f}|{d['us_per_pass_median']:.1f}|{d['median']:.2f}|{d['paired_ratio_median']:.4f}|")
    md.append('')
derived['frames']=frames

with open(RES / 'derived_metrics.json', 'w', encoding='utf-8') as f: json.dump(derived, f, ensure_ascii=False, indent=2)
with open(RES / 'derived_tables.md', 'w', encoding='utf-8') as f: f.write('\n'.join(md) + '\n')
print('wrote derived metrics/tables; timing rows', len(timing))
