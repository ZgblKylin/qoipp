#!/usr/bin/env python3
"""Measured line-budget accounting using the c99ref15 counting rule."""
import importlib.util, json, sys
sys.dont_write_bytecode = True
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
spec = importlib.util.spec_from_file_location('cnt15', ROOT / 'research/qoi-next/c99ref15/count_lines.py')
cnt = importlib.util.module_from_spec(spec); spec.loader.exec_module(cnt)

def count(path):
    lines, code = cnt.count_file(str(path))
    return sum(code), len(lines), {n: c for n, c, a, b in cnt.functions(lines, code)}

def main():
    ex15 = ROOT / 'research/qoi-next/exp15/ex15.h'
    B = ROOT / 'bin/qoi-next-research/build-exp16-port/inc'
    ref15 = ROOT / 'research/qoi-next/c99ref15/qoi_next.h'
    proto = HERE / 'ex16_port_proto.h'
    ex_c, ex_p, ex_f = count(ex15)
    none_c, none_p, _ = count(B / 'crc_none/ex15.h')
    ref_c, ref_p, ref_f = count(ref15)
    pr_c, pr_p, pr_f = count(proto)
    shared = ['proto_rd64','proto_wr64','proto_rd32','proto_wr32','proto_badd','proto_bsub8','proto_mag64',
              'proto_bias64','proto_unbias64','proto_width_d','proto_pack8','proto_unpack8','proto_put16',
              'proto_get16','proto_prefix8','proto_line8']
    shared_c = sum(pr_f.get(k, 0) for k in shared)
    u128_fns = ['ex_bw_bits','ex_bw_wide','ex_bw_finish','ex_br_more','ex_br_bits','ex_bw_pack','ex_br_unpack']
    u128_c = sum(ex_f.get(k, 0) for k in u128_fns) + 2  # ExBW/ExBR typedef lines
    zz_c = 18  # ex_zz[256] initializer lines 56-72 + closing line 73
    rep = {
        'rule': 'c99ref15/count_lines.py strip_comments + count non-blank non-comment physical lines',
        'ex15': {'counted': ex_c, 'physical': ex_p, 'crc_removed_variant_counted': none_c,
                 'crc_removed_variant_physical': none_p, 'crc_line_delta_counted': ex_c - none_c,
                 'crc_line_delta_physical': ex_p - none_p},
        'c99ref15': {'counted': ref_c, 'physical': ref_p, 'qn_crc32_counted': ref_f.get('qn_crc32'),
                     'qn_rd32_counted': ref_f.get('qn_rd32'), 'crc_est_delta_counted': ref_f.get('qn_crc32', 0) + ref_f.get('qn_rd32', 0) + 3},
        'ex15_u128_bitio': {'functions_counted': {k: ex_f.get(k) for k in u128_fns},
                            'typedef_fields_counted': 2, 'total_counted': u128_c,
                            'replacement_proto_helpers': ['proto_rd64 (1)','proto_wr64 (1)','proto_put16 (8)','proto_get16 (11)'],
                            'replacement_counted': 21, 'net_saving_counted': u128_c - 21},
        'ex15_zigzag': {'ex_zz_table_counted': zz_c, 'ex_zz8': ex_f.get('ex_zz8'), 'ex_unzz64': ex_f.get('ex_unzz64'),
                        'ex_fold_or': ex_f.get('ex_fold_or')},
        'prototype': {'counted': pr_c, 'physical': pr_p, 'functions': pr_f,
                      'shared_helper_functions_counted': shared_c, 'shared_helpers_plus_tables_est': shared_c + 2,
                      'block_enc_dec_counted': pr_f.get('proto_enc_block', 0) + pr_f.get('proto_dec_block', 0),
                      'container_api_counted': pr_f.get('proto_encode', 0) + pr_f.get('proto_decode', 0)},
    }
    (HERE / 'results/line_budget.json').write_text(json.dumps(rep, indent=1) + '\n')
    print(json.dumps(rep, indent=1))
    return 0

if __name__ == '__main__':
    raise SystemExit(main())