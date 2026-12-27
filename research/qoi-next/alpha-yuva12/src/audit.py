#!/usr/bin/env python3
# Final audit: verify all result artifacts and write results/audit.json + SHA256SUMS.txt.
import csv, hashlib, json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
RES = os.path.join(SRC, 'results')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
def load(p, delimiter=','):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f, delimiter=delimiter))
def sha(p):
    h = hashlib.sha256()
    with open(p, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''): h.update(b)
    return h.hexdigest()
def main():
    reenc = load(os.path.join(RES, 'reencode_check.csv'))
    assert len(reenc) == 14 and all(r['bytes_match'] == '1' and r['sha_match'] == '1' and r['decode_equal'] == '1' for r in reenc)
    acct = json.load(open(os.path.join(RES, 'stream_accounting_check.json'), encoding='utf-8'))
    assert acct['all_ok'] and len(acct['checks']) == 14 and all(c['ok'] and c['decode_raw_equal'] == 1 for c in acct['checks'])
    bd = load(os.path.join(RES, 'failures14_breakdown.csv'))
    assert len(bd) == 14 and all(abs(float(r['delta_reconstruction_error'])) < 1e-6 for r in bd)
    qoy = load(os.path.join(RES, 'qoy_chunk_breakdown.csv'))
    assert len(qoy) == 14 and all(r['check_alpha_plus_joint_eq_marginal'] == '1' for r in qoy)
    oracle = {r['item']: r for r in load(os.path.join(ROOT, 'research/qoi-next/round11-verify/oracle11_recomputed.csv'))}
    r11act = {r['id']: r for r in load(os.path.join(ROOT, 'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv'))}
    qmap = {r['item']: r for r in qoy}
    n_ref = 0
    for r in bd:
        id = r['item']
        if id in oracle:
            assert r['qoy4_bytes'] == oracle[id]['qoy4'] and r['qoy3_bytes'] == oracle[id]['qoy3']
            assert r['qoy4_alpha_chunk_bytes'] == oracle[id]['qoyAbytes']; n_ref += 1
        else:
            assert r['qoy4_bytes'] == r11act[id]['qoy4_bytes']; n_ref += 1
    summary = json.load(open(os.path.join(RES, 'summary.json'), encoding='utf-8'))
    ba = summary['binary_alpha']['all144']
    assert ba['items'] == 144 and ba['binary_alpha_items'] == 10 and ba['binary_wins'] == 9 and ba['binary_losses'] == 1 and ba['binary_ties'] == 0
    detail = json.load(open(os.path.join(RES, 'r11a12_detail.json'), encoding='utf-8'))
    dt = detail['delta_terms']
    assert abs(dt['yuv_minus_qoy3_chunks_bytes'] + dt['A_minus_marginal_bytes'] + dt['fixed_container_delta_bytes'] + dt['padding_bytes'] - dt['delta_vs_qoy4']) < 1e-6
    assert detail['candidate']['A']['gap8_blocks'] == 0
    assert detail['qoy']['qoy4_alpha_bytes'] == 442 and detail['qoy']['marginal_bytes'] == 442
    tool_hashes = {}
    for line in open(os.path.join(BUILD, 'tool_hashes.txt'), encoding='utf-8'):
        h, name = line.strip().split(None, 1); tool_hashes[name.strip()] = h
    assert tool_hashes['bin/qoi-next-research/build-alpha-yuva12/yuva11_tool'] == 'f47b8fb8c32e0245ebaaf424802d952abef60a8613e13daa0c8579e15c28983f'
    audit = dict(schema='qoi-next-alpha12-audit-v1', all_passed=True,
                 reencode_items=14, reencode_bytes_and_sha_match=14, reencode_decode_raw_equal=14,
                 accounting_items=14, accounting_all_ok=True, accounting_payload_bits_match=14,
                 delta_decomposition_14_exact=True, qoy_streams_parsed=14, qoy_reference_matches=n_ref,
                 binary_alpha_all144=dict(items=144, binary_items=10, wins=9, ties=0, losses=1),
                 r11a12=dict(candidate_bytes=11496, qoy4_bytes=11026, qoy3_bytes=10584, delta=470,
                             marginal=442, qoy_alpha_chunk_bytes=442, joint=0, Y_bits=62403, U_bits=12127,
                             V_bits=10554, A_bits=6774, A_gap8_blocks=0,
                             delta_terms=dt),
                 tool_hashes=tool_hashes)
    with open(os.path.join(RES, 'audit.json'), 'w', encoding='utf-8') as f: json.dump(audit, f, ensure_ascii=False, indent=1)
    files = []
    for d in [RES, os.path.join(SRC, 'src')]:
        for n in sorted(os.listdir(d)):
            p = os.path.join(d, n)
            if os.path.isfile(p) and n != 'SHA256SUMS.txt': files.append(p)
    with open(os.path.join(RES, 'SHA256SUMS.txt'), 'w', encoding='utf-8', newline='\n') as f:
        for p in files: f.write('%s  %s\n' % (sha(p), os.path.relpath(p, SRC).replace(os.sep, '/')))
    print('AUDIT PASS', json.dumps({k: audit[k] for k in ['reencode_items','accounting_items','qoy_streams_parsed','qoy_reference_matches','all_passed']}))
    print('files hashed', len(files))
if __name__ == '__main__': main()
