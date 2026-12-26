#!/usr/bin/env python3
"""Aggregate mem10 CSVs and dumped stream byte counts into summary.json."""
import csv, glob, json, os, sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[4]
R = ROOT / 'research/qoi-next/mem10/results'
B = ROOT / 'bin/qoi-next-research/build-mem10'

def table(name):
    with open(R / name, newline='', encoding='utf-8') as f:
        return list(csv.DictReader(f))

def colsum(rows, key):
    return sum(int(r[key]) for r in rows if r.get(key, '') not in ('', 'na'))

def count_eq(rows, key, val='1'):
    return sum(1 for r in rows if str(r.get(key, '')) == val)

def main():
    out = {}
    y9 = table('matrix_yuv9.csv')
    y10 = table('matrix_yuva10.csv')
    boundary = table('boundary.csv')
    ws = table('workspace.csv')
    cur = table('current_impl_alloc.csv')
    ra = table('read_audit.csv')
    st = table('selftest.csv')
    out['yuv9_matrix'] = {
        'items': len(y9), 'main_items': sum(1 for r in y9 if not r['id'].startswith('r9v')),
        'video_items': sum(1 for r in y9 if r['id'].startswith('r9v')),
        'all_ok': count_eq(y9, 'all_ok'), 'expected_match': count_eq(y9, 'expected_match'),
        'bytes_equal_5_modes': count_eq(y9, 'bytes_equal'), 'stats_equal': count_eq(y9, 'stats_equal'),
        'read_audit_eq': count_eq(y9, 'read_audit_eq'), 'dec_whole_eq': count_eq(y9, 'dec_whole_eq'),
        'dec_row_ip_eq': count_eq(y9, 'dec_row_ip_eq'), 'dec_owned_eq': count_eq(y9, 'dec_owned_eq'), 'ref_decode_eq': count_eq(y9, 'ref_decode_eq'),
        'sum_raw': colsum(y9, 'raw_bytes'), 'sum_ref': colsum(y9, 'ref_bytes'), 'sum_expected': colsum(y9, 'expected_bytes'),
        'sum_expected_main': sum(int(r['expected_bytes']) for r in y9 if not r['id'].startswith('r9v')),
        'sum_expected_video': sum(int(r['expected_bytes']) for r in y9 if r['id'].startswith('r9v')),
        'max_w': max(int(r['w']) for r in y9), 'max_h': max(int(r['h']) for r in y9),
        'sum_rows': colsum(y9, 'rows'), 'sum_copied_rows': colsum(y9, 'copied_rows'),
        'max_stage_peak_whole': max(int(r['stage_peak_whole']) for r in y9),
        'max_stage_peak_row': max(int(r['stage_peak_row']) for r in y9),
        'sum_mode_bytes': [colsum(y9, k) for k in ['whole_strict_bytes','whole_twopass_bytes','row_strict_bytes','row_twopass_bytes','owned_bytes']],
    }
    out['yuva10_matrix'] = {
        'items': len(y10), 'all_ok': count_eq(y10, 'all_ok'), 'expected_match': count_eq(y10, 'expected_match'),
        'bytes_equal_5_modes': count_eq(y10, 'bytes_equal'), 'stats_equal': count_eq(y10, 'stats_equal'),
        'read_audit_eq': count_eq(y10, 'read_audit_eq'), 'dec_whole_eq': count_eq(y10, 'dec_whole_eq'),
        'dec_row_ip_eq': count_eq(y10, 'dec_row_ip_eq'), 'dec_owned_eq': count_eq(y10, 'dec_owned_eq'), 'ref_decode_eq': count_eq(y10, 'ref_decode_eq'),
        'actual_present': sum(1 for r in y10 if r.get('actual_bytes', '') != ''),
        'actual_match': count_eq(y10, 'actual_match'),
        'sum_raw': colsum(y10, 'raw_bytes'), 'sum_ref': colsum(y10, 'ref_bytes'), 'sum_expected': colsum(y10, 'expected_bytes'),
        'max_w': max(int(r['w']) for r in y10), 'max_h': max(int(r['h']) for r in y10),
        'sum_rows': colsum(y10, 'rows'), 'sum_copied_rows': colsum(y10, 'copied_rows'),
        'max_stage_peak_whole': max(int(r['stage_peak_whole']) for r in y10),
        'max_stage_peak_row': max(int(r['stage_peak_row']) for r in y10),
        'sum_mode_bytes': [colsum(y10, k) for k in ['whole_strict_bytes','whole_twopass_bytes','row_strict_bytes','row_twopass_bytes','owned_bytes']],
    }
    maxres = [r for r in boundary if r['w'] == '65536' and r['pattern'] == 'maxresid']
    out['boundary'] = {
        'cases': len(boundary), 'passed': count_eq(boundary, 'all_ok'),
        'formats': sorted(set(r['fmt'] for r in boundary)),
        'widths': sorted(set(int(r['w']) for r in boundary)),
        'max_stage_peak': max(int(r['stage_peak_row']) for r in boundary + boundary) if boundary else 0,
        'max_stage_peak_whole': max(int(r['stage_peak_whole']) for r in boundary),
        'max_stage_peak_row': max(int(r['stage_peak_row']) for r in boundary),
        'w65536_maxresid_rows': len(maxres),
        'w65536_maxresid_stage_peak_row': sorted(set(int(r['stage_peak_row']) for r in maxres)),
    }
    out['workspace'] = {
        'rows': len(ws), 'core_all_zero': all(int(r['core_new_calls']) == 0 and int(r['core_new_bytes']) == 0 for r in ws),
        'profiles': sorted(set(r['profile'] for r in ws)),
        'size_rows': [int(r['bytes']) for r in table('sizeof.csv')],
    }
    out['current_impl_alloc'] = {
        'rows': len(cur),
        'w65536': {r['impl'] + '_' + r['operation']: {'calls': int(r['new_calls']), 'bytes': int(r['new_bytes']), 'formula': r['formula']} for r in cur if r['width'] == '65536'},
        'w64': {r['impl'] + '_' + r['operation']: {'calls': int(r['new_calls']), 'bytes': int(r['new_bytes']), 'formula': r['formula']} for r in cur if r['width'] == '64'},
    }
    out['read_audit'] = {
        'cases': len(ra), 'strict_ok': count_eq(ra, 'strict_ok'), 'twopass_ge_once': count_eq(ra, 'twopass_ge_once'),
        'w65536_mixed': [r for r in ra if r['width'] == '65536' and r['pattern'] == 'mixed'],
    }
    out['selftest'] = {'tests': len(st), 'passed': count_eq(st, 'ok')}

    def file_stats(pattern):
        files = sorted(glob.glob(str(pattern)))
        return {'files': len(files), 'bytes': sum(os.path.getsize(f) for f in files)}
    out['streams'] = {
        'yuv9_dump': file_stats(B / 'streams/yuv9/*.qny9-flags7'),
        'yuva10_dump': file_stats(B / 'streams/yuva10/*.qna9v2-yuva'),
        'yuva10_actual': file_stats(ROOT / 'bin/qoi-next-research/build-yuva10/streams/**/*.qna9v2-yuva'),
    }
    checks = []
    checks.append(('yuv9 320 all_ok', out['yuv9_matrix']['all_ok'] == 320))
    checks.append(('yuv9 sum matches expected', out['yuv9_matrix']['sum_ref'] == out['yuv9_matrix']['sum_expected']))
    checks.append(('yuv9 main expected 600720356', out['yuv9_matrix']['sum_expected_main'] == 600720356))
    checks.append(('yuva10 45 all_ok', out['yuva10_matrix']['all_ok'] == 45))
    checks.append(('yuva10 sum matches expected 14344293', out['yuva10_matrix']['sum_ref'] == 14344293 == out['yuva10_matrix']['sum_expected']))
    checks.append(('yuva10 actual all matched', out['yuva10_matrix']['actual_match'] == 45))
    checks.append(('boundary all passed', out['boundary']['passed'] == out['boundary']['cases']))
    checks.append(('boundary max stage 67584', out['boundary']['max_stage_peak_row'] == 67584))
    checks.append(('workspace core zero', out['workspace']['core_all_zero']))
    checks.append(('normalized read audit strict all', out['read_audit']['strict_ok'] == out['read_audit']['cases']))
    checks.append(('selftest all passed', out['selftest']['passed'] == out['selftest']['tests']))
    checks.append(('yuv9 dump bytes == sum_ref', out['streams']['yuv9_dump']['bytes'] == out['yuv9_matrix']['sum_ref']))
    checks.append(('yuva10 dump bytes == sum_ref', out['streams']['yuva10_dump']['bytes'] == out['yuva10_matrix']['sum_ref']))
    checks.append(('yuva10 actual bytes == sum_ref', out['streams']['yuva10_actual']['bytes'] == out['yuva10_matrix']['sum_ref']))
    out['checks'] = [{'name': n, 'ok': bool(v)} for n, v in checks]
    out['all_checks_ok'] = all(v for _, v in checks)
    with open(R / 'summary.json', 'w', encoding='utf-8') as f:
        json.dump(out, f, ensure_ascii=False, indent=2)
        f.write('\n')
    for n, v in checks:
        print(('PASS ' if v else 'FAIL ') + n)
    print('summary written:', R / 'summary.json')
    if not out['all_checks_ok']:
        sys.exit(1)

if __name__ == '__main__':
    main()
