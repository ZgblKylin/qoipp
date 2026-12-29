#!/usr/bin/env python3
"""Summarize CRC ablation: kernel microbench + end-to-end CPU13 short screening."""
import json, re
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
B = ROOT / 'bin/qoi-next-research/build-exp16-port'
RES = HERE / 'results'

def parse_micro(path):
    out = {}
    for line in path.read_text().splitlines():
        m = re.match(r'^(crc_serial|crc_slice4|crc_slice8|swar4) (.*)$', line)
        if not m: continue
        d = {'name': m.group(1)}
        for k, v in re.findall(r'([a-zA-Z0-9_]+)=([^ ]+)', m.group(2)):
            d[k] = v
        out[d['name']] = d
    return out

def main():
    micro = parse_micro(B / 'logs/crc_micro.log')
    t = json.loads((RES / 'timing_crc.json').read_text())
    sinfo = json.loads((B / 'streams/streams_info.json').read_text())
    ratio = sinfo['stream_bytes'] / sinfo['raw_bytes']
    rep = {'non_final': True, 'cpu': 13, 'manifest': 'research/qoi-next/perf14/manifests/i420_strat.tsv',
           'items': sinfo['items'], 'raw_bytes': sinfo['raw_bytes'], 'stream_bytes': sinfo['stream_bytes'],
           'compression_ratio': ratio, 'micro': {}, 'end_to_end': {}, 'claims': {}}
    for name, d in micro.items():
        isb = float(d['instr_per_streamB']); csb = float(d['cycles_per_streamB'])
        rep['micro'][name] = {'instr_per_streamB': isb, 'cycles_per_streamB': csb,
                              'instr_per_rawB': isb * ratio, 'cycles_per_rawB': csb * ratio,
                              'MBps_stream': float(d['MBps_stream']), 'ns_per_streamB': float(d['ns_per_streamB']),
                              'digest': d['digest'], 'passes': int(d['passes'])}
    for lab in t['labels']:
        rep['end_to_end'][lab] = {}
        for op in ['encode', 'decode']:
            d = t['data'][lab][op]
            none = t['data']['crc_none'][op]
            orig = t['data']['crc_orig'][op]
            rep['end_to_end'][lab][op] = {
                'mbps_median': d['mbps_median'], 'instr_per_B_median': d['instr_per_B_median'],
                'cycles_per_B_median': d['cycles_per_B_median'],
                'instr_delta_vs_none': d['instr_per_B_median'] - none['instr_per_B_median'],
                'cycles_delta_vs_none': d['cycles_per_B_median'] - none['cycles_per_B_median'],
                'cycles_delta_vs_orig': d['cycles_per_B_median'] - orig['cycles_per_B_median'],
                'cycles_pct_of_orig': (d['cycles_per_B_median'] - none['cycles_per_B_median']) / orig['cycles_per_B_median'] * 100.0 if lab != 'crc_none' else 0.0,
                'mbps_ratio_none_over_label_median': none['mbps_median'] / d['mbps_median'],
                'mbps_ratio_none_over_label_paired': t['data'][lab][op]['vs_none']['mbps_ratio_none_over_label'],
            }
    # Expected end-to-end instruction delta from kernel: instr/streamB * ratio.
    kernel_name = {'crc_serial': 'crc_serial', 'crc_slice4': 'crc_slice4', 'crc_slice8': 'crc_slice8', 'crc_swar': 'swar4'}
    for lab, kn in kernel_name.items():
        for op in ['encode', 'decode']:
            exp = rep['micro'][kn]['instr_per_streamB'] * ratio
            got = rep['end_to_end'][lab][op]['instr_delta_vs_none']
            rep['end_to_end'][lab][op]['kernel_expected_instr_per_B'] = exp
            rep['end_to_end'][lab][op]['kernel_vs_measured_instr_ratio'] = got / exp if exp else 0.0
    o = rep['end_to_end']['crc_orig']; n = rep['end_to_end']['crc_none']
    rep['claims'] = {
        'decode_cycles_increase_pct_orig_vs_none': (o['decode']['cycles_per_B_median'] - n['decode']['cycles_per_B_median']) / o['decode']['cycles_per_B_median'] * 100.0,
        'encode_cycles_increase_pct_orig_vs_none': (o['encode']['cycles_per_B_median'] - n['encode']['cycles_per_B_median']) / o['encode']['cycles_per_B_median'] * 100.0,
        'decode_instr_delta_per_B_orig_vs_none': o['decode']['instr_per_B_median'] - n['decode']['instr_per_B_median'],
        'decode_instr_increase_pct_orig_vs_none': (o['decode']['instr_per_B_median'] - n['decode']['instr_per_B_median']) / o['decode']['instr_per_B_median'] * 100.0,
        'encode_instr_delta_per_B_orig_vs_none': o['encode']['instr_per_B_median'] - n['encode']['instr_per_B_median'],
        'decode_throughput_gain_pct_none_vs_orig': (n['decode']['mbps_median'] / o['decode']['mbps_median'] - 1.0) * 100.0,
        'encode_throughput_gain_pct_none_vs_orig': (n['encode']['mbps_median'] / o['encode']['mbps_median'] - 1.0) * 100.0,
        'decode_cycles_orig_vs_none_ratio': o['decode']['cycles_per_B_median'] / n['decode']['cycles_per_B_median'],
        'encode_cycles_orig_vs_none_ratio': o['encode']['cycles_per_B_median'] / n['encode']['cycles_per_B_median'],
    }
    (RES / 'crc_ablation_summary.json').write_text(json.dumps(rep, indent=1) + '\n')
    print('kernel microbench (per compressed/stream byte and per raw byte; compression ratio %.6f):' % ratio)
    for k, v in rep['micro'].items():
        print(f"  {k:10s} instr/B={v['instr_per_streamB']:.3f} cyc/B={v['cycles_per_streamB']:.3f} instr/rawB={v['instr_per_rawB']:.3f} cyc/rawB={v['cycles_per_rawB']:.3f} MB/s={v['MBps_stream']:.1f}")
    print('end-to-end CPU13 short screening (public API, 3 rounds, target 40 ms, warmup 15 ms, non-final):')
    for lab in t['labels']:
        for op in ['encode', 'decode']:
            d = rep['end_to_end'][lab][op]
            print(f"  {lab:10s} {op:6s} MB/s={d['mbps_median']:7.2f} instr/B={d['instr_per_B_median']:7.3f} cyc/B={d['cycles_per_B_median']:6.3f} d_instr={d['instr_delta_vs_none']:7.3f} d_cyc={d['cycles_delta_vs_none']:7.3f} pct_cyc_of_orig={d['cycles_pct_of_orig']:6.2f}%")
    print('claims:', json.dumps(rep['claims'], indent=1))
    print('wrote', RES / 'crc_ablation_summary.json')
    return 0

if __name__ == '__main__':
    raise SystemExit(main())