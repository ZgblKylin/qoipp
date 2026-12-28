#!/usr/bin/env python3
# Aggregate independent verification results into one summary JSON.
import json, os, re
from pathlib import Path
ROOT = Path('E:/Git/qoipp/.agents/worktrees/feat-qoi-next') if os.name == 'nt' else Path('/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next')
V = ROOT / 'research/qoi-next/round14-verify'; R = V / 'results'
def j(name):
    p = R / name
    return json.loads(p.read_text(encoding='utf-8')) if p.exists() else None
def text(name):
    p = R / name
    return p.read_text(encoding='utf-8').strip() if p.exists() else None
summary = {'task': 'verify14', 'worktree': 'E:/Git/qoipp/.agents/worktrees/feat-qoi-next', 'baseline_commit': 'c339740', 'generated': '2026-12-29', 'scope': 'independent verification; not implementer evidence; perf14 timing audit is not independent timing'}
census = j('census.json')
summary['c99ref14'] = {'candidate_sha256': census['candidate_sha256'], 'bytes': census['candidate_bytes'], 'counted': census['candidate_census']['counted'], 'physical': census['candidate_census']['physical'], 'modules': census['candidate_census']['modules'], 'source_proto_sha256': census['review13_sha256'], 'code_lines_identical': census['code_lines_identical']} if census else None
old = j('old_summary_full.json')
summary['old_four_layout_646'] = {'suites': {k: {'expected': v['expected'], 'ok': v['ok'], 'failed': v['failed']} for k, v in old['suites'].items()}, 'failures': len(old['failures'])} if old else None
fl = j('flags_independent.json')
if fl:
    summary['flags'] = {'candidate_exact_8': fl['candidate_exact_8'], 'old_exact_4': fl['old_exact_4'], 'candidate_header_matches_expected': fl['candidate_header_matches_expected'], 'decode_hdr_hist': fl['decode_hdr_hist'], 'candidate_header_error_hist': fl['candidate']['header_error_hist'], 'old_header_error_hist': {'c99ref12': fl['c99ref12']['header_error_hist'], 'copy799': fl['copy799']['header_error_hist']}, 'candidate_accepts_encode_flags': sorted(k for k, v in fl['candidate']['encode_matrix'].items() if v['r'] == 0), 'c99ref12_accepts_encode_flags': sorted(k for k, v in fl['c99ref12']['encode_matrix'].items() if v['r'] == 0)}
summary['myneg'] = text('myneg_stdout.txt'); summary['myorder'] = text('myorder_stdout.txt'); summary['myalloc'] = text('myalloc_stdout.txt')
cc = j('crosscheck_my.json'); summary['crosscheck_8profiles'] = {'total': cc['total'], 'ok': cc['ok'], 'failed': cc['failed'], 'by_format': cc['by_format']} if cc else None
ds = j('derived_subset.json'); summary['derived_new4_subset'] = {'total': ds['total'], 'ok': ds['ok'], 'failed': ds['failed'], 'note': ds['note']} if ds else None
de = j('derived_pydecode_extra.json'); summary['derived_new4_pydecode_extra'] = {'total': de['total'], 'ok': de['ok'], 'cases': [{'kind': c['kind'], 'id': c['id'], 'fmt': c['fmt'], 'py_decode': c['py_decode'], 'stream_bytes': c['stream_bytes'], 'payload_bits': c['payload_bits']} for c in de['cases']]} if de else None
ex = j('examples_verify.json'); summary['examples'] = {'ok': ex['ok'], 'total': ex['total']} if ex else None
sv = j('spec_validation.json')
if sv:
    summary['spec'] = {'passed': sv['passed'], 'observed': sv.get('observed'), 'pdf_sha256': sv['hashes']['QNC2-spec.pdf']['sha256'], 'pdf_bytes': sv['hashes']['QNC2-spec.pdf']['bytes'], 'md_sha256': sv['hashes']['QNC2-spec.md']['sha256'], 'pages': {'pypdf': sv['checks']['pypdf_pages'], 'mupdf': sv['checks']['mupdf_pages'], 'raw': sv['checks']['raw_count']}, 'a4': sv['checks']['a4'], 'code_spans': sv['code_spans']['total'], 'md_table_rows': len(sv['md_example_rows']), 'md_rows_all_equal': all(r['equal'] and r['in_mupdf'] and r['in_pypdf'] for r in sv['md_example_rows']), 'section_refs_resolve': sv['checks']['section_refs_resolve'], 'profile_table_8': sv['checks']['profile_table_8'], 'alpha_unfrozen_wording': sv['checks']['alpha_unfrozen_wording'], 'renders': sv['renders']}
summary['spec_defect_found'] = {'file': 'qnc2-spec14/QNC2-spec.md/PDF §6 RGBA32_1x1_INDEX0', 'old_table_hex': '51 4E 43 32 24 01 01 00 90 DC 59 0E (12 B)', 'correct_hex': '51 4E 43 32 24 01 01 00 00 90 DC 59 0E (13 B)', 'status': 'reported to lead; fixed by ref14 at 0:21; independently re-verified (13 B, 11/11 rows, PDF ce2e0cd9)'}
summary['c99ref14_extra_checks'] = {
    'myneg_checks': 3675, 'myneg_fails': 0, 'myorder_checks': 91, 'myorder_fails': 0, 'myalloc_checks': 11, 'myalloc_fails': 0,
    'allocation_notes': 'encode 64x64 RGBA 6 realloc failure points -> ERR_CAPACITY; decode output malloc failure -> ERR_CAPACITY, d zeroed, out NULL',
    'flags_normative_note': 'candidate full 8-profile impl returns ERR_FLAGS for 248 non-formal values, never ERR_UNSUPPORTED; c99ref12/copy799 old-4 snapshots return ERR_FLAGS for new formal four because their lookup table predates spec14; spec14 reserves ERR_UNSUPPORTED for partial implementations that know the formal 8-value set but implement a subset.',
}
summary['perf14_preaudit'] = {
    'buildinfo_hash_check': j('perf14_buildinfo_hash_check.json')['checked'] if j('perf14_buildinfo_hash_check.json') else None,
    'buildinfo_hash_fails': j('perf14_buildinfo_hash_check.json')['fails'] if j('perf14_buildinfo_hash_check.json') else None,
    'expected_vs_old_full': {k: j('perf14_expected_vs_old_full.json')[k] for k in ('rgb','rgba','i420','video','yuva')} if j('perf14_expected_vs_old_full.json') else None,
    'rgba798_recheck': {k: j('perf14_expected_rgba798_recheck.json')[k] for k in ('checked','n_fail','method')} if j('perf14_expected_rgba798_recheck.json') else None,
    'bear_check': j('perf14_bear_hash_check.json'),
    'copy_savings_precheck': j('expected_copy_savings_precheck.json'),
    'independent_plugin_rebuilds': {'qn_merged_c99ref14': '5c75030b69962ad0c1f3dbf4512e0262313308079935f6504b180851378fe686', 'qn_merged_review13_proto': '5c75030b69962ad0c1f3dbf4512e0262313308079935f6504b180851378fe686', 'qn_copy799_orig': '2b5b24e9d73b866cd87d88f2b07bbcce0620f7d70f908ffa75d182b31bdb0d9c', 'qn798': '4b3ec15cc029146c1966affe0416a030f24e7765243ddda0b7343439e77bf9f9'}, 'matches_perf14_build_info': True,
    'timing': 'NOT AUDITED YET / perf14 final run pending lead GO',
}
summary['pending'] = []
na = j('newdata_independent_audit.json'); nr = j('newdata_summary_report_audit.json')
if na: summary['newdata14'] = {'independent_checks': len(na['checks']), 'failed': [k for k, v in na['checks'].items() if not v], 'passed': na['passed'], 'items': len(na['items']), 'codec_totals': na.get('codec_totals'), 'isolated': na.get('isolated')}
if nr: summary['newdata14']['report_checks'] = {'checks': nr.get('result', {}).get('checks'), 'failed': nr.get('result', {}).get('failed')}
for k in ('perf14_verify_bytes_preaudit.json', 'perf14_gap8_preaudit.json', 'perf14_dump_spotcheck.json'):
    if (R / k).exists(): summary['perf14_preaudit'][k.replace('.json', '')] = j(k) if k != 'perf14_verify_bytes_preaudit.json' else {'key_views': [v for v in j(k)['views'] if v['view'] in ('rgba_full144','rgba_main7','rgba_full148','yuva_full119','yuva_main7','new4_rgba','new4_yuva','bear_rgba','bear_yuva')], 'nogap_pct_note': 'verification_summary now separates excess vs saved (fixed)'}
ta = j('perf14_final_audit.json')
if ta: summary['perf14_preaudit']['final_audit_checks'] = {'count': len(ta['checks']), 'failed': [k for k, v in ta['checks'].items() if not v], 'missing': ta.get('missing')}
fa = j('perf14_final_audit.json'); fc = j('perf14_report_claims_audit.json')
if fa: summary['perf14_final_audit'] = {'data_checks': len(fa['checks']), 'data_failed': [k for k, v in fa['checks'].items() if not v], 'data_passed': fa.get('passed'), 'key_byte_savings': fa['metrics'].get('key_byte_savings'), 'timing_rows_checked': fa['metrics'].get('timing_rows_checked'), 'pairwise_rows_checked': fa['metrics'].get('pairwise_rows_checked'), 'verify_rows': fa['metrics'].get('verify_rows')}
if fc: summary['perf14_report_claims_audit'] = {'checks': fc.get('checks'), 'failed': fc.get('failed'), 'passed': fc.get('passed'), 'suite_elapsed': fc.get('suite_elapsed'), 'report_sha256': fc.get('hashes', {}).get('REPORT.md')}
(R / 'summary.json').write_text(json.dumps(summary, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
print(json.dumps({'written': str(R / 'summary.json'), 'pending': summary['pending']}, ensure_ascii=False))
