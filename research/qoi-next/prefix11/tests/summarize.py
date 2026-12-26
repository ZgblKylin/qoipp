#!/usr/bin/env python3
# Summarize prefix11 tracked CSVs. Reads only result CSVs, read-only yuva11
# actual streams, and our ignored dumped streams.
import csv, hashlib, json, pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[4]
R = ROOT / 'research/qoi-next/prefix11'
OUT = R / 'results'
B = ROOT / 'bin/qoi-next-research/build-prefix11'
checks = []
def ck(name, ok, detail):
    checks.append({'name': name, 'ok': bool(ok), 'detail': str(detail)})

def read(name):
    p = OUT / name
    if not p.exists(): return None
    with open(p, newline='', encoding='utf-8') as h:
        return list(csv.DictReader(h))

def ints(rows, col):
    return [int(r[col]) for r in rows if r.get(col, '') != '']

def basic(name, rows, expect_min_rows=1):
    if rows is None:
        ck(name + '_present', False, 'missing'); return
    ck(name + '_rows', len(rows) >= expect_min_rows, len(rows))
    ok = sum(1 for r in rows if r.get('all_ok') == '1')
    ck(name + '_all_ok', ok == len(rows), f'{ok}/{len(rows)}')
    real = [r for r in rows if r.get('set') != 'negative' and r.get('raw_bytes', '') != '']
    bad = [r['id'] for r in real if r.get('external_reads') != r.get('raw_bytes')]
    ck(name + '_external_reads_eq_raw', len(bad) == 0, f'{len(real)} rows; bad={bad[:5]}')
    sp = [int(r['stage_bytes_peak']) for r in real if r.get('variant') == 'stage']
    sb = [int(r['stage_bits_peak']) for r in real if r.get('variant') == 'stage']
    gp = [int(r['group_bytes_peak']) for r in real if r.get('variant') == 'stage']
    dp = [int(r['stage_data_peak']) for r in real if r.get('variant') == 'stage']
    hp = [int(r['stage_bits_peak']) for r in real if r.get('variant') == 'hist']
    if sp:
        ck(name + '_stage_bytes_le_4608', max(sp) <= 4608, max(sp))
        ck(name + '_stage_bits_le_36864', max(sb) <= 36864, max(sb))
        ck(name + '_group_le_16', max(gp) <= 16, max(gp))
        ck(name + '_stage_data_le_4623', max(dp) <= 4623, max(dp))
        ck(name + '_hist_variant_no_stage', max(hp) == 0, max(hp))

sel = read('selftest.csv'); basic('selftest', sel)
if sel:
    neg = [r for r in sel if r.get('set') == 'negative']
    ck('selftest_negative_count', len(neg) == 7, len(neg))
    ck('selftest_negative_all_ok', all(r['all_ok'] == '1' for r in neg), len(neg))
    w = [r for r in sel if r['id'] == 'w65536' and r['variant'] == 'stage']
    if w:
        ck('selftest_w65536_stage_bytes_max_4607', max(int(r['stage_bytes_peak']) for r in w) == 4607,
           max(int(r['stage_bytes_peak']) for r in w))
        ck('selftest_w65536_stage_bits_max_36855', max(int(r['stage_bits_peak']) for r in w) == 36855,
           max(int(r['stage_bits_peak']) for r in w))
        ck('selftest_w65536_stage_data_max_4623', max(int(r['stage_data_peak']) for r in w) == 4623,
           max(int(r['stage_data_peak']) for r in w))

bnd = read('boundary.csv'); basic('boundary', bnd, 1000)
if bnd:
    ck('boundary_profiles_three', sorted(set(r['profile'] for r in bnd)) == ['QNC2_0x0D', 'QNC2_0x15', 'YUVA10_FLAGS7'],
       sorted(set(r['profile'] for r in bnd)))
    srows = [r for r in bnd if r['variant'] == 'stage']
    ck('boundary_found_4607', any(int(r['stage_bytes_peak']) == 4607 for r in srows),
       sum(1 for r in srows if int(r['stage_bytes_peak']) == 4607))

y9 = read('matrix_yuv9.csv'); basic('matrix_yuv9', y9)
if y9:
    hist = [r for r in y9 if r['variant'] == 'hist']
    ck('yuv9_items_320', len(hist) == 320 and len(set(r['id'] for r in hist)) == 320, len(hist))
    main = [r for r in hist if r['set'] == 'main306']; video = [r for r in hist if r['set'] == 'video14']
    ck('yuv9_main306_count', len(main) == 306, len(main))
    ck('yuv9_video14_count', len(video) == 14, len(video))
    sm = sum(int(r['ref_bytes']) for r in main); sv = sum(int(r['ref_bytes']) for r in video)
    ck('yuv9_main_ref_sum_600720356', sm == 600720356, sm)
    ck('yuv9_video_ref_sum_18207831', sv == 18207831, sv)
    ck('yuv9_ref_sum_618928187', sm + sv == 618928187, sm + sv)
    sr = sum(int(r['raw_bytes']) for r in hist)
    ck('yuv9_raw_sum_2078679780', sr == 2078679780, sr)
    ck('yuv9_both_variants_present', len(y9) == 640, len(y9))

yu = read('matrix_yuva10.csv'); basic('matrix_yuva10', yu)
if yu:
    hist = [r for r in yu if r['variant'] == 'hist']
    ck('yuva_items_119', len(set(r['id'] for r in hist)) == 119, len(set(r['id'] for r in hist)))
    ck('yuva_old45_count', len(set(r['id'] for r in hist if r['set'] == 'old45')) == 45, len(set(r['id'] for r in hist if r['set'] == 'old45')))
    ck('yuva_new74_count', len(set(r['id'] for r in hist if r['set'] == 'new74')) == 74, len(set(r['id'] for r in hist if r['set'] == 'new74')))
    def ssum(profile, item_set=None):
        return sum(int(r['ref_bytes']) for r in hist if r['profile'] == profile and (item_set is None or r['set'] == item_set))
    ck('yuva_flags7_old45_sum_14344293', ssum('YUVA10_FLAGS7', 'old45') == 14344293, ssum('YUVA10_FLAGS7', 'old45'))
    ck('yuva_qnc2base_old45_sum_14343413', ssum('QNC2_0x05', 'old45') == 14343413, ssum('QNC2_0x05', 'old45'))
    ck('yuva_qnc2rowrun_old45_sum_14340714', ssum('QNC2_0x0D', 'old45') == 14340714, ssum('QNC2_0x0D', 'old45'))
    ck('yuva_qnc2gap8_all119_sum_21851087', ssum('QNC2_0x15') == 21851087, ssum('QNC2_0x15'))
    ck('yuva_expected_rows_952', len(yu) == 952, len(yu))

# gap8 actual SHA comparison: our hist stream vs yuva11 actual
actual = ROOT / 'bin/qoi-next-research/build-yuva11/streams'
dumped = B / 'streams/yuva/qnc2gap8'
sha_rows = []
sh = hashlib.sha256
if actual.is_dir() and dumped.is_dir():
    afiles = sorted(actual.glob('*.qnc2'))
    for a in afiles:
        d = dumped / (a.stem + '.qnc2.bin')
        if not d.exists():
            sha_rows.append((a.stem, 'missing_ours', '', '')); continue
        ha = sh(a.read_bytes()).hexdigest(); hd = sh(d.read_bytes()).hexdigest()
        sha_rows.append((a.stem, 'match' if ha == hd else 'mismatch', str(a.stat().st_size), ha))
    with open(OUT / 'gap8_actual_sha.csv', 'w', newline='', encoding='utf-8') as h:
        w = csv.writer(h, lineterminator='\n'); w.writerow(['id', 'match', 'bytes', 'sha256_actual'])
        w.writerows(sha_rows)
    ck('gap8_actual_sha_119', len(sha_rows) == 119 and all(r[1] == 'match' for r in sha_rows), f'{len(sha_rows)} rows; match={sum(1 for r in sha_rows if r[1]=="match")}')

# manifest of our dumped streams
if (B / 'streams').is_dir():
    with open(OUT / 'streams_sha256.csv', 'w', newline='', encoding='utf-8') as h:
        w = csv.writer(h, lineterminator='\n'); w.writerow(['relpath', 'bytes', 'sha256'])
        n = 0
        for p in sorted((B / 'streams').rglob('*')):
            if p.is_file():
                data = p.read_bytes(); w.writerow([str(p.relative_to(B)), len(data), sh(data).hexdigest()]); n += 1
        ck('streams_dumped_present', n > 0, n)

ok = all(c['ok'] for c in checks)
summary = {'task': 'prefix11 task-58', 'all_pass': ok, 'checks': checks,
           'note': 'Design-set regression only: YUV9 320 (306+14) and YUVA10 119 (old45+new74) are not new holdout.'}
with open(OUT / 'summary.json', 'w', encoding='utf-8') as h:
    json.dump(summary, h, ensure_ascii=False, indent=2); h.write('\n')
print(json.dumps({'all_pass': ok, 'checks': [c for c in checks if not c['ok']]}, ensure_ascii=False))
print('checks total', len(checks), 'failed', sum(1 for c in checks if not c['ok']))
sys.exit(0 if ok else 1)
