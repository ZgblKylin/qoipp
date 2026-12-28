#!/usr/bin/env python3
"""Check QOY probe semantics: I420=3 channels/6-byte blocks, YUVA=4 channels/10-byte blocks, layout conversion scope."""
import csv, json, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
P = ROOT / 'research/qoi-next/perf14'
B = ROOT / 'bin/qoi-next-research/build-perf14'
RES = P / 'results'
def rows(path):
    with open(path, encoding='utf-8-sig', newline='') as f: return list(csv.DictReader(f))
def main():
    out = {'expected': {'i420': {'channels': 3, 'native_bytes_per_2x2_block': 6},
                        'yuva': {'channels': 4, 'native_bytes_per_2x2_block': 10}},
           'groups': {}, 'failures': []}
    for suite, fmt, bb in [('i420_strat', 'i420', 6), ('yuva_strat', 'yuva', 10)]:
        vdir = B / 'verify' / (suite + '_timing_plugins')
        vfile = vdir / 'verify.csv'
        if not vfile.exists():
            out['failures'].append(suite + ':missing_verify_csv'); continue
        vr = rows(vfile)
        g = {'verify_rows': len(vr), 'labels': {}}
        for label in ('qoy_core', 'qoy_e2e'):
            rr = [r for r in vr if r['label'] == label]
            ok_native = 0; ok_raw = 0; ok_own = 0; odd_padded = 0; max_extra = 0
            for r in rr:
                w = int(r['width']); h = int(r['height']); cw = (w + 1) // 2; ch = (h + 1) // 2
                native = cw * ch * bb; raw = int(r['raw_bytes']); prepared = int(r['prepared_bytes'])
                if label == 'qoy_core':
                    ok_native += int(prepared == native)
                    if native > raw: odd_padded += 1; max_extra = max(max_extra, native - raw)
                else:
                    ok_raw += int(prepared == raw)
                ok_own += int(r['own_public_ok'] == '1' and r['own_prealloc_ok'] == '1')
            g['labels'][label] = {'items': len(rr), 'prepared_equals_native_block_formula': ok_native,
                                  'prepared_equals_planar_raw': ok_raw, 'own_public_and_prealloc_ok': ok_own,
                                  'odd_dimension_padding_items': odd_padded, 'max_native_extra_bytes': max_extra}
            if label == 'qoy_core' and ok_native != len(rr): out['failures'].append(suite + ':qoy_core_native_size')
            if label == 'qoy_e2e' and ok_raw != len(rr): out['failures'].append(suite + ':qoy_e2e_raw_size')
            if ok_own != len(rr): out['failures'].append(suite + ':' + label + ':verify')
        out['groups'][suite] = g
    (RES / 'qoy_channel_check.json').write_text(json.dumps(out, ensure_ascii=False, indent=1) + '\n', encoding='utf-8')
    print(json.dumps(out, ensure_ascii=False, indent=1))
    return 0 if not out['failures'] else 1
if __name__ == '__main__': sys.exit(main())