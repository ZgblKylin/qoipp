#!/usr/bin/env python3
"""Independent stdlib-only verification of QNC2 streams and result tables (no C++ codec used)."""
import csv, hashlib, os, struct, sys, zlib
from pathlib import Path
ROOT = Path(__file__).resolve().parents[3]
RES = ROOT / 'research/qoi-next/container10/results'
BUILD = ROOT / 'bin/qoi-next-research/build-container10'
checks = 0
def ck(ok, msg):
    global checks
    checks += 1
    if not ok: raise AssertionError(msg)
def read_uleb(b, off):
    v = 0
    for i in range(3):
        ck(off < len(b), 'uleb eof')
        x = b[off]; off += 1; v |= (x & 0x7F) << (7 * i)
        if not (x & 0x80):
            ck(not (i > 0 and x == 0), 'noncanonical uleb')
            return v, off
    raise AssertionError('overlong uleb')
def parse_container(b, expected_flags):
    ck(len(b) >= 11, 'stream too short')
    ck(b[:4] == b'QNC2', 'magic')
    ck(b[4] == expected_flags, 'flags')
    w, off = read_uleb(b, 5)
    h, off = read_uleb(b, off)
    H = off
    ck(len(b) >= H + 4, 'tail missing')
    stored = struct.unpack('<I', b[-4:])[0]
    ck((zlib.crc32(b[:-4]) & 0xFFFFFFFF) == stored, 'crc32')
    return w, h, H, len(b) - H - 4
def bits_at(payload, pos, n):
    v = 0
    for i in range(n):
        byte = payload[(pos + i) >> 3]
        ck(((pos + i) >> 3) < len(payload), 'payload eof')
        v |= ((byte >> ((pos + i) & 7)) & 1) << i
    return v, pos + n
def main():
    rows = list(csv.DictReader(open(RES / 'comparison.csv', newline='', encoding='utf-8')))
    ck(len(rows) == 45, '45 rows')
    manifest = {(r['id'], r['mode']): r for r in csv.DictReader(open(BUILD / 'streams.tsv', newline='', encoding='utf-8'), delimiter='\t')}
    ck(len(manifest) == 90, '90 streams')
    rawrows = {r['id']: r for r in csv.DictReader(open(ROOT / 'bin/qoi-next-research/build-alpha9/review9.tsv', newline='', encoding='utf-8'), delimiter='\t')}
    tot = {k: 0 for k in ('qoy4_bytes','qna9v2_bytes','qnc2_base_bytes','qnc2_rowrun_bytes','rowrun_minus_base_bytes')}
    lt=eq=gt=0; nonpure=[0,0,0]
    flat_values = {}
    for r in rows:
        ck(r['base_roundtrip'] == '1' and r['rowrun_roundtrip'] == '1' and r['base_payload_bit_exact_vs_v2'] == '1', r['item']+' flags')
        for k in tot: tot[k] += int(r[k])
        W, H = int(r['width']), int(r['height'])
        for mode, tag, colbytes, colbits in (('base','qnc2-base','qnc2_base_bytes','base_payload_bits'), ('rowrun','qnc2-rowrun','qnc2_rowrun_bytes','rowrun_payload_bits')):
            mr = manifest[(r['item'], mode)]
            p = ROOT / mr['stream']; ck(p.exists(), 'stream exists '+str(p))
            b = p.read_bytes()
            ck(len(b) == int(r[colbytes]) == int(mr['bytes']), 'size '+r['item']+' '+mode)
            ck(hashlib.sha256(b).hexdigest() == mr['sha256'], 'sha '+r['item']+' '+mode)
            ck(int(mr['width']) == W and int(mr['height']) == H, 'manifest dims')
            w, h, hlen, payload_bytes = parse_container(b, 0x05 if mode == 'base' else 0x0D)
            ck(w == W and h == H, 'header dims '+r['item']+' '+mode)
            bits = int(r[colbits]); ck(payload_bytes == (bits + 7)//8, 'payload bytes '+r['item']+' '+mode)
            ck(hlen == int(r['header_bytes']), 'header len')
            if bits & 7:
                ck((b[hlen + payload_bytes - 1] >> (bits & 7)) == 0, 'padding zero')
            if mode == 'base':
                ck(w, 'w')
                v2 = (ROOT / 'bin/qoi-next-research/build-yuva10/streams' / r['set'] / (r['item'] + '.qna9v2-yuva')).read_bytes()
                ck(v2[:4] == b'QNA9' and v2[4] == 2 and v2[5] == 1 and v2[6] == 7 and v2[7] == 20, 'v2 header')
                ck(v2[-12:] == struct.pack('<Q', bits) + struct.pack('<I', zlib.crc32(v2[20:-12]) & 0xFFFFFFFF), 'v2 tail')
                ck(b[hlen:-4] == v2[20:-12], 'base payload equals yuva10 actual '+r['item'])
        rb = int(r['qnc2_rowrun_bytes']); bb = int(r['qnc2_base_bytes']); qb = int(r['qoy4_bytes'])
        ck(rb - bb == int(r['rowrun_minus_base_bytes']), 'delta base')
        ck((r['rowrun_vs_qoy4'] == '<') == (rb < qb), 'sign rowrun qoy4')
        ck((r['base_vs_qoy4'] == '<') == (bb < qb), 'sign base qoy4')
        if rb < bb: lt += 1
        elif rb == bb: eq += 1
        else: gt += 1
        if r['item'] not in ('syn_flat_transparent','syn_flat_semitransparent'):
            if rb < bb: nonpure[0] += 1
            elif rb == bb: nonpure[1] += 1
            else: nonpure[2] += 1
        if r['item'] in ('syn_flat_transparent','syn_flat_semitransparent'):
            ck(rb == 26 and qb == 34, 'flat 26 vs 34')
            raw = (ROOT / rawrows[r['item']]['yuva420p']).read_bytes()
            b = (ROOT / manifest[(r['item'],'rowrun')]['stream']).read_bytes()
            w,h,hlen,pb = parse_container(b, 0x0D); bits = int(r['rowrun_payload_bits']); ck(bits == 104 and pb == 13, 'flat bits')
            payload = b[hlen:hlen+pb]; pos = 0; cw=(w+1)//2; ch=(h+1)//2
            dims = [(w,h),(cw,ch),(cw,ch),(w,h)]; offs=[0,w*h,w*h+cw*ch,w*h+2*cw*ch]; vals=[]
            for (pw,ph),off in zip(dims,offs):
                pre, pos = bits_at(payload, pos, 2); ck(pre == 3, 'CONST_RUN prefix')
                v, pos = bits_at(payload, pos, 8)
                k = 0
                while True:
                    bit, pos = bits_at(payload, pos, 1)
                    if bit: break
                    k += 1; ck(k <= 16, 'gamma k')
                rbits, pos = bits_at(payload, pos, k) if k else (0, pos)
                # bits_at reads LSB-first; gamma suffix is MSB-first, so reverse k bits.
                rev = 0
                for i in range(k): rev |= ((rbits >> i) & 1) << (k - 1 - i)
                n = (1 << k) | rev; ck(n == ph, 'CONST_RUN count')
                vals.append(v)
                ck(raw[off:off+pw*ph] == bytes([v])*(pw*ph), 'flat raw plane matches value '+r['item'])
            flat_values[r['item']] = vals
            ck(pos == bits, 'flat consumes all bits')
    ck(tot['qnc2_rowrun_bytes'] == 14340714, 'rowrun total')
    ck(tot['qnc2_base_bytes'] == 14343413, 'base total')
    ck(tot['qna9v2_bytes'] == 14344293, 'v2 total')
    ck(tot['qoy4_bytes'] == 19733097, 'qoy4 total')
    ck((lt, eq, gt) == (38, 4, 3), 'rowrun/base sign')
    ck(tuple(nonpure) == (36, 4, 3), 'nonpure sign')
    ck(tot['rowrun_minus_base_bytes'] == -2699, 'total delta base')
    ck(lt, 'lt')
    print('independent_verify: PASS checks=%d items=45 streams=90' % checks)
    print('totals', tot)
    print('flat decoded plane values', flat_values)
if __name__ == '__main__':
    try: main()
    except AssertionError as e:
        print('FAIL:', e); sys.exit(1)
