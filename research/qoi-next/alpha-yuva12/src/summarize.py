#!/usr/bin/env python3
# Join actual-stream accounting, QOY actual chunk accounting and metadata into the 14-row
# failure breakdown, additive decomposition and binary-alpha context over all 144 design items.
import csv, json, os
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
RES = os.path.join(SRC, 'results')
def load(rel, delimiter=','):
    with open(os.path.join(ROOT, rel), encoding='utf-8', newline='') as f:
        return list(csv.DictReader(f, delimiter=delimiter))
def loadabs(p, delimiter=','):
    with open(p, encoding='utf-8', newline='') as f: return list(csv.DictReader(f, delimiter=delimiter))
def main():
    meta = loadabs(os.path.join(RES, 'items14_meta.csv'))
    tot = {r['item']: r for r in loadabs(os.path.join(RES, 'stream_totals.csv'))}
    qoy = {r['item']: r for r in loadabs(os.path.join(RES, 'qoy_chunk_breakdown.csv'))}
    oracle = {r['item']: r for r in load('research/qoi-next/round11-verify/oracle11_recomputed.csv')}
    r11act = {r['id']: r for r in load('research/qoi-next/round11-newdata/results/r11_candidates_actual.csv')}
    rows = []; checks = []
    for m in sorted(meta, key=lambda r: int(r['order'])):
        id = m['item']; t = tot[id]; q = qoy[id]
        w = int(m['width']); h = int(m['height'])
        cand = int(t['bytes']); q4 = int(q['qoy4_bytes']); q3 = int(q['qoy3_bytes']); delta = cand - q4
        marg = q4 - q3; alpha_chunks = int(q['qoy4_alpha_chunk_bytes']); joint = int(q['non_alpha_joint_delta_bytes'])
        yuv_bits = int(t['yuv_bits']); a_bits = int(t['A_bits']); payload_bits = int(t['payload_bits'])
        q3_chunks = q3 - 22; fixed = int(t['header_bytes']) + 4 - 22; pad_bytes = int(t['pad_bits']) / 8.0
        yuv_minus_q3 = yuv_bits / 8.0 - q3_chunks
        a_minus_marg = a_bits / 8.0 - marg
        a_minus_qoyA = a_bits / 8.0 - alpha_chunks
        recon = yuv_minus_q3 + a_minus_marg + fixed + pad_bytes
        assert abs(recon - delta) < 1e-9, (id, recon, delta)
        assert marg == alpha_chunks + joint
        if id in oracle:
            assert q4 == int(oracle[id]['qoy4']) and q3 == int(oracle[id]['qoy3']), id
            assert alpha_chunks == int(oracle[id]['qoyAbytes']), (id, alpha_chunks, oracle[id]['qoyAbytes'])
            qoy_ref = 'oracle11_recomputed.csv qoy4/qoy3/qoyAbytes'
        else:
            assert q4 == int(r11act[id]['qoy4_bytes']), id
            qoy_ref = 'r11_candidates_actual.csv qoy4_bytes; qoy3 computed with untouched qoy.h'
        checks.append(dict(item=id, delta_reconstruction_ok=1, qoy_reference=qoy_ref))
        row = dict(item=id, group=m['group'], width=w, height=h, pixels=int(m['pixels']),
                   alpha_unique=int(m['alpha_unique']), alpha_zero_pct=float(m['alpha_zero_pct']),
                   alpha_partial_pct=float(m['alpha_partial_pct']), K_rgba=m['K_rgba'],
                   candidate_bytes=cand, qoy4_bytes=q4, delta_vs_qoy4=delta, qoy3_bytes=q3,
                   qoy4_minus_qoy3_marginal_bytes=marg, qoy4_alpha_chunk_bytes=alpha_chunks,
                   non_alpha_joint_delta_bytes=joint,
                   Y_bits=int(t['Y_bits']), U_bits=int(t['U_bits']), V_bits=int(t['V_bits']), A_bits=a_bits,
                   yuv_bits=yuv_bits, Y_bytes_div8=t['Y_bytes_div8'], U_bytes_div8=t['U_bytes_div8'],
                   V_bytes_div8=t['V_bytes_div8'], A_bytes_div8=t['A_bytes_div8'], yuv_bytes_div8=t['yuv_bytes_div8'],
                   A_share_pct=round(100.0 * a_bits / payload_bits, 4), yuv_share_pct=round(100.0 * yuv_bits / payload_bits, 4),
                   yuv_minus_qoy3_chunks_bytes=round(yuv_minus_q3, 4),
                   A_minus_marginal_bytes=round(a_minus_marg, 4),
                   A_minus_qoy_alpha_chunks_bytes=round(a_minus_qoyA, 4),
                   fixed_container_delta_bytes=fixed, padding_bytes=pad_bytes,
                   delta_reconstructed=round(recon, 4), delta_reconstruction_error=round(recon - delta, 9),
                   header_bytes=int(t['header_bytes']), payload_bits=payload_bits, payload_bytes=int(t['payload_bytes']),
                   pad_bits=int(t['pad_bits']), tail_bytes=int(t['tail_bytes']),
                   gap8_blocks=int(t['gap8_blocks']), gap8_full_blocks=int(t['gap8_full_blocks']),
                   gap8_tail_blocks=int(t['gap8_tail_blocks']), gap8_left_blocks=int(t['gap8_left_blocks']),
                   gap8_up_blocks=int(t['gap8_up_blocks']), gap8_bits=int(t['gap8_bits']),
                   gap8_header_bits=int(t['gap8_header_bits']), gap8_body_bits=int(t['gap8_body_bits']),
                   gap8_gamma_bits=int(t['gap8_gamma_bits']), gap8_value_bits=int(t['gap8_value_bits']),
                   legacy_left_blocks=int(t['legacy_left_blocks']), legacy_left_nonzero_blocks=int(t['legacy_left_nonzero_blocks']),
                   legacy_left_zero_tag0_blocks=int(t['legacy_left_zero_tag0_blocks']),
                   legacy_left_zero_tag0_full_blocks=int(t['legacy_left_zero_tag0_full_blocks']),
                   legacy_left_zero_tag0_tail_blocks=int(t['legacy_left_zero_tag0_tail_blocks']),
                   legacy_left_bits=int(t['legacy_left_bits']), legacy_up_blocks=int(t['legacy_up_blocks']),
                   legacy_up_bits=int(t['legacy_up_bits']), zero_run_tokens=int(t['zero_run_tokens']),
                   zero_run_blocks_token_covered=int(t['zero_run_blocks']), zero_run_bits=int(t['zero_run_bits']),
                   zero_left_full_blocks=int(t['zero_left_full_blocks']),
                   row_coded=int(t['row_coded']), const_runs=int(t['const_runs']), const_rows=int(t['const_rows']),
                   repeat_runs=int(t['repeat_runs']), repeat_rows=int(t['repeat_rows']),
                   row_envelope_bits=int(t['row_envelope_bits']))
        rows.append(row)
    with open(os.path.join(RES, 'failures14_breakdown.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.DictWriter(f, fieldnames=list(rows[0].keys())); wtr.writeheader(); wtr.writerows(rows)
    # ---- binary-alpha context over all 144 design items (old 119 + new 25) ----
    oldcomp = load('research/qoi-next/yuva11/results/comparison.csv')
    a9 = {r['id']: r for r in load('research/qoi-next/alpha9/items_alpha9.tsv', '\t')}
    r10 = {r['id']: r for r in load('research/qoi-next/round10-newdata/results/newdata_items.csv')}
    r11i = {r['id']: r for r in load('research/qoi-next/round11-newdata/results/r11_items.csv')}
    ctx = []
    for r in oldcomp:
        id = r['item']; m = a9[id] if r['subset'] == 'old45' else r10[id]
        cand = int(r['total_bytes']); q4 = int(r['qoy4_bytes']); delta = cand - q4
        uniq = int(m['alpha_unique'])
        ctx.append(dict(item=id, set=r['subset'], width=int(m['width']), height=int(m['height']), alpha_unique=uniq,
                        binary_alpha=int(uniq <= 2), alpha_zero_pct=float(m['alpha_zero_pct']), alpha_partial_pct=float(m['alpha_partial_pct']),
                        candidate_bytes=cand, qoy4_bytes=q4, delta_vs_qoy4=delta,
                        outcome=('win' if delta < 0 else ('loss' if delta > 0 else 'tie'))))
    for id, r in r11act.items():
        m = r11i[id]; cand = int(r['yuva11_0x15_bytes']); q4 = int(r['qoy4_bytes']); delta = cand - q4; uniq = int(m['alpha_unique'])
        ctx.append(dict(item=id, set='new25', width=int(m['width']), height=int(m['height']), alpha_unique=uniq,
                        binary_alpha=int(uniq <= 2), alpha_zero_pct=float(m['alpha_zero_pct']), alpha_partial_pct=float(m['alpha_partial_pct']),
                        candidate_bytes=cand, qoy4_bytes=q4, delta_vs_qoy4=delta,
                        outcome=('win' if delta < 0 else ('loss' if delta > 0 else 'tie'))))
    assert len(ctx) == 144, len(ctx)
    with open(os.path.join(RES, 'all144_binary_alpha_context.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.DictWriter(f, fieldnames=list(ctx[0].keys())); wtr.writeheader(); wtr.writerows(ctx)
    def alpha_summary(rows, name):
        b = [r for r in rows if r['binary_alpha'] == 1]
        return dict(scope=name, items=len(rows), binary_alpha_items=len(b),
                    binary_wins=sum(1 for r in b if r['outcome'] == 'win'), binary_ties=sum(1 for r in b if r['outcome'] == 'tie'),
                    binary_losses=sum(1 for r in b if r['outcome'] == 'loss'),
                    binary_items=[(r['item'], r['set'], r['alpha_unique'], r['width'], r['height'], r['alpha_zero_pct'], r['delta_vs_qoy4'], r['outcome']) for r in b],
                    losses_with_binary_alpha=[r['item'] for r in b if r['outcome'] == 'loss'])
    summary = dict(schema='qoi-next-alpha12-summary-v1', items=14, delta_checks=checks,
                   binary_alpha=dict(all144=alpha_summary(ctx, 'all144'),
                                     old119=alpha_summary(ctx[:119], 'old119'), new25=alpha_summary(ctx[119:], 'new25'),
                                     failures14=alpha_summary([r for r in ctx if r['item'] in set(x['item'] for x in rows)], 'failures14')))
    with open(os.path.join(RES, 'summary.json'), 'w', encoding='utf-8') as f: json.dump(summary, f, ensure_ascii=False, indent=1)
    print('item | cand qoy4 delta qoy3 marg argA joint | YUVbits Abits | yuv-Q3chunks A-marg A-QOYA | gap8(full/tail L/Up) legacyL legacyUp zeroRUNtok/blocks rows(coded/const/repeat)')
    for r in rows:
        print('%s | %d %d %+d %d %d %d %d | %d %d | %+.2f %+.2f %+.2f | g8 %d(%d/%d %d/%d) legL %d legUp %d ztok %d/%d rows %d/%d/%d' % (
            r['item'], r['candidate_bytes'], r['qoy4_bytes'], r['delta_vs_qoy4'], r['qoy3_bytes'], r['qoy4_minus_qoy3_marginal_bytes'], r['qoy4_alpha_chunk_bytes'], r['non_alpha_joint_delta_bytes'],
            r['yuv_bits'], r['A_bits'], r['yuv_minus_qoy3_chunks_bytes'], r['A_minus_marginal_bytes'], r['A_minus_qoy_alpha_chunks_bytes'],
            r['gap8_blocks'], r['gap8_full_blocks'], r['gap8_tail_blocks'], r['gap8_left_blocks'], r['gap8_up_blocks'], r['legacy_left_blocks'], r['legacy_up_blocks'], r['zero_run_tokens'], r['zero_run_blocks_token_covered'], r['row_coded'], r['const_rows'], r['repeat_rows']))
    print('--- binary alpha context all144:', json.dumps({k: summary['binary_alpha']['all144'][k] for k in ['items','binary_alpha_items','binary_wins','binary_ties','binary_losses']}, ensure_ascii=False))
    print('binary items:', summary['binary_alpha']['all144']['binary_items'])
    print('old119:', {k: summary['binary_alpha']['old119'][k] for k in ['items','binary_alpha_items','binary_wins','binary_ties','binary_losses']})
    print('new25:', {k: summary['binary_alpha']['new25'][k] for k in ['items','binary_alpha_items','binary_wins','binary_ties','binary_losses']})
if __name__ == '__main__': main()
