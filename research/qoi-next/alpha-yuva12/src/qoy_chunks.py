#!/usr/bin/env python3
# Parse actual upstream QOY4/QOY3 streams (third_party/qoy.h, untouched) by chunk.
# QOY chunks are byte aligned; this attributes every chunk byte to alpha / colour / RUN
# and separates QOY4-QOY3 marginal into explicit alpha chunks and non-alpha joint delta.
import csv, json, os, struct
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
ALPHA_TAGS = {0xF8: ('A18', 2), 0xF9: ('A42', 2), 0xFA: ('A44', 3), 0xFB: ('A48', 5)}
def parse_qoy(stream):
    assert stream[:4] == b'qoyf', 'bad qoy magic'
    w, h = struct.unpack_from('>II', stream, 4); channels = stream[12]; colorspace = stream[13]
    n = len(stream); end = n - 8; pos = 14
    assert stream[end:] == b'\xff' * 8, 'qoy EOF padding missing'
    out = dict(width=w, height=h, channels=channels, colorspace=colorspace, header_bytes=14, eof_bytes=8,
               total_bytes=n, chunk_bytes=0, alpha_bytes=0, colour_bytes=0, run_bytes=0, run_blocks=0,
               alpha_chunks=0, colour_chunks=0, run_chunks=0, counts={})
    def add(name, sz, cat, blocks=0):
        out['counts'][name] = out['counts'].get(name, 0) + 1; out[cat] += sz; out['chunk_bytes'] += sz
        if blocks: out['run_blocks'] += blocks
    while pos < end:
        b = stream[pos]
        if b < 0x80: add('321', 2, 'colour_bytes'); pos += 2; out['colour_chunks'] += 1
        elif b < 0xC0: add('433', 3, 'colour_bytes'); pos += 3; out['colour_chunks'] += 1
        elif b < 0xE0: add('554', 4, 'colour_bytes'); pos += 4; out['colour_chunks'] += 1
        elif b < 0xF0: add('666', 5, 'colour_bytes'); pos += 5; out['colour_chunks'] += 1
        elif b < 0xF8: add('865', 6, 'colour_bytes'); pos += 6; out['colour_chunks'] += 1
        elif b in ALPHA_TAGS:
            name, sz = ALPHA_TAGS[b]; add(name, sz, 'alpha_bytes'); pos += sz; out['alpha_chunks'] += 1
        elif b == 0xFC: add('RUN_1', 1, 'run_bytes', 1); pos += 1; out['run_chunks'] += 1
        elif b == 0xFD:
            b1 = stream[pos + 1]
            if b1 & 0x80:
                cnt = ((b1 & 0x7F) << 8 | stream[pos + 2]) + 130; add('RUN_X15', 3, 'run_bytes', cnt); pos += 3
            else:
                cnt = (b1 & 0x7F) + 2; add('RUN_X7', 2, 'run_bytes', cnt); pos += 2
            out['run_chunks'] += 1
        elif b == 0xFE: add('888', 7, 'colour_bytes'); pos += 7; out['colour_chunks'] += 1
        else: raise AssertionError('unexpected QOY chunk tag 0x%02x at %d/%d' % (b, pos, n))
        if pos > end: raise AssertionError('QOY chunk overruns EOF marker')
    assert pos == end, 'QOY stream did not end at EOF marker'
    assert out['chunk_bytes'] == n - 22, 'QOY chunk sum'
    assert out['alpha_bytes'] + out['colour_bytes'] + out['run_bytes'] == out['chunk_bytes']
    return out
def main():
    rows = []; detail = {}
    for m in csv.DictReader(open(os.path.join(BUILD, 'items14.tsv'), encoding='utf-8', newline=''), delimiter='\t'):
        id = m['id']; w = int(m['width']); h = int(m['height'])
        s4 = open(os.path.join(BUILD, 'recon', 'qoy4', id + '.qoy'), 'rb').read()
        s3 = open(os.path.join(BUILD, 'recon', 'qoy3', id + '.qoy'), 'rb').read()
        q4 = parse_qoy(s4); q3 = parse_qoy(s3)
        assert (q4['width'], q4['height'], q4['channels'], q4['colorspace']) == (w, h, 4, 0), (id, q4['channels'])
        assert (q3['width'], q3['height'], q3['channels'], q3['colorspace']) == (w, h, 3, 0), (id, q3['channels'])
        assert q4['alpha_bytes'] >= 0 and q3['alpha_bytes'] == 0, (id, q3['alpha_chunks'])
        assert q4['total_bytes'] == q4['chunk_bytes'] + 22 and q3['total_bytes'] == q3['chunk_bytes'] + 22
        assert q4['run_blocks'] + q4['colour_chunks'] + q4['alpha_chunks'] == q4['run_blocks'] + q4['colour_chunks'] + q4['alpha_chunks']
        marginal = q4['total_bytes'] - q3['total_bytes']
        non_alpha_delta = (q4['colour_bytes'] + q4['run_bytes']) - (q3['colour_bytes'] + q3['run_bytes'])
        assert marginal == q4['alpha_bytes'] + non_alpha_delta
        row = dict(item=id, width=w, height=h, qoy4_bytes=q4['total_bytes'], qoy3_bytes=q3['total_bytes'], marginal_bytes=marginal,
                   qoy4_chunk_bytes=q4['chunk_bytes'], qoy4_alpha_chunk_bytes=q4['alpha_bytes'],
                   qoy4_colour_chunk_bytes=q4['colour_bytes'], qoy4_run_chunk_bytes=q4['run_bytes'],
                   qoy4_alpha_chunks=q4['alpha_chunks'], qoy4_colour_chunks=q4['colour_chunks'], qoy4_run_chunks=q4['run_chunks'],
                   qoy4_run_blocks=q4['run_blocks'], qoy3_chunk_bytes=q3['chunk_bytes'], qoy3_colour_chunk_bytes=q3['colour_bytes'],
                   qoy3_run_chunk_bytes=q3['run_bytes'], qoy3_colour_chunks=q3['colour_chunks'], qoy3_run_chunks=q3['run_chunks'],
                   qoy3_run_blocks=q3['run_blocks'], non_alpha_joint_delta_bytes=non_alpha_delta,
                   check_alpha_plus_joint_eq_marginal=int(q4['alpha_bytes'] + non_alpha_delta == marginal))
        rows.append(row)
        detail[id] = dict(qoy4=q4, qoy3=q3, marginal_bytes=marginal, non_alpha_joint_delta_bytes=non_alpha_delta)
        print(id, 'qoy4', q4['total_bytes'], 'qoy3', q3['total_bytes'], 'marginal', marginal,
              'alphaChunks', q4['alpha_bytes'], 'colour4', q4['colour_bytes'], 'run4', q4['run_bytes'],
              'colour3', q3['colour_bytes'], 'run3', q3['run_bytes'], 'joint', non_alpha_delta)
    with open(os.path.join(SRC, 'results', 'qoy_chunk_breakdown.csv'), 'w', encoding='utf-8', newline='') as f:
        wtr = csv.DictWriter(f, fieldnames=list(rows[0].keys())); wtr.writeheader(); wtr.writerows(rows)
    with open(os.path.join(SRC, 'results', 'qoy_chunk_counts.json'), 'w', encoding='utf-8') as f: json.dump(detail, f, ensure_ascii=False, indent=1)
    print('all QOY chunk streams parsed and sums verified')
if __name__ == '__main__': main()
