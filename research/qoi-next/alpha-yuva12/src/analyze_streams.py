#!/usr/bin/env python3
# Independent bit-accurate accounting parser for actual QNC2 0x15 (YUVA11) streams.
# Written for alpha-yuva12 from research/qoi-next/yuva11/FORMAT.md; it decodes the whole
# stream, verifies raw equality/padding/CRC, and attributes every payload bit to a plane
# and a token category (row envelope, gap8 header/body, legacy GH UP/LEFT, zero-RUN).
import csv, hashlib, json, os, struct, sys, zlib
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..', '..'))
SRC = os.path.join(ROOT, 'research', 'qoi-next', 'alpha-yuva12')
BUILD = os.path.join(ROOT, 'bin', 'qoi-next-research', 'build-alpha-yuva12')
MAGIC = b'QNC2'
WIDTHS = (0, 2, 3, 4, 5, 6, 7, 8)
UNZIG = tuple((u >> 1) ^ -(u & 1) for u in range(256))
MASKS = tuple((1 << n) - 1 for n in range(33))
class DecodeError(Exception): pass
def read_gamma(br):
    get = br.get; k = 0
    while get(1) == 0:
        k += 1
        if k > 16: raise DecodeError('ERR_RUN overlong gamma')
    r = 0
    for _ in range(k): r = (r << 1) | get(1)
    return (1 << k) | r
class BitReader:
    __slots__ = ('data', 'pos', 'total')
    def __init__(self, data): self.data = data; self.pos = 0; self.total = len(data) * 8
    def get(self, n):
        if n == 0: return 0
        pos = self.pos
        if pos + n > self.total: raise DecodeError('ERR_TRUNCATED payload bits')
        b = pos >> 3
        v = int.from_bytes(self.data[b:b + 4], 'little') >> (pos & 7)
        self.pos = pos + n
        return v & MASKS[n]
def _read_uleb(data, off):
    val = 0
    for i in range(3):
        b = data[off + i]; val |= (b & 0x7F) << (7 * i)
        if (b & 0x80) == 0:
            if i > 0 and b == 0: raise DecodeError('ERR_GRAMMAR overlong uleb')
            return val, i + 1
    raise DecodeError('ERR_LIMIT uleb')
def parse_header(stream):
    n = len(stream)
    if n < 5 or bytes(stream[:4]) != MAGIC: raise DecodeError('ERR_MAGIC/TRUNCATED')
    f = stream[4]
    if f != 0x15: raise DecodeError('ERR_FLAGS expected 0x15')
    w, uw = _read_uleb(stream, 5); h, uh = _read_uleb(stream, 5 + uw)
    cw = (w + 1) // 2; ch = (h + 1) // 2; wh = w * h; cc = cw * ch
    return w, h, f, 5 + uw + uh, wh + 2 * cc + wh
def decode_gh(br, tag, row, above, x, n):
    get = br.get; unzig = UNZIG
    if tag < 0 or tag > 14: raise DecodeError('ERR_GRAMMAR bad GH tag')
    if tag < 8:
        w = WIDTHS[tag]
        if above is None:
            prev = 0 if x == 0 else row[x - 1]
            if w == 0: row[x:x + n] = bytes([prev]) * n
            else:
                for i in range(n):
                    prev = (prev + unzig[get(w)]) & 255; row[x + i] = prev
        else:
            if w == 0: row[x:x + n] = above[x:x + n]
            else:
                for i in range(n): row[x + i] = (above[x + i] + unzig[get(w)]) & 255
    elif tag < 14:
        k = tag - 8
        if above is None: prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            q = 0
            while get(1) == 0:
                q += 1
                if q > 255: raise DecodeError('ERR_BITS rice unary')
            rem = get(k) if k else 0; u = (q << k) | rem
            if u > 255: raise DecodeError('ERR_BITS rice u')
            d = unzig[u]
            if above is None: prev = (prev + d) & 255; row[x + i] = prev
            else: row[x + i] = (above[x + i] + d) & 255
    else:
        if above is None: prev = 0 if x == 0 else row[x - 1]
        for i in range(n):
            u = 0; got = False
            for j in range(4):
                if get(1): u = j; got = True; break
            if not got:
                u = get(8)
                if u < 4: raise DecodeError('ERR_GRAMMAR noncanonical tag14')
            d = unzig[u]
            if above is None: prev = (prev + d) & 255; row[x + i] = prev
            else: row[x + i] = (above[x + i] + d) & 255
PLANE_FIELDS = [
 'bits','row_coded','row_coded_prefix_bits',
 'const_runs','const_rows','const_bits','repeat_runs','repeat_rows','repeat_bits',
 'gap8_blocks','gap8_full_blocks','gap8_tail_blocks','gap8_left_blocks','gap8_up_blocks',
 'gap8_header_bits','gap8_body_bits','gap8_gamma_bits','gap8_value_bits','gap8_bits',
 'gap8_full_bits','gap8_tail_bits','gap8_nonzero_samples',
 'legacy_left_blocks','legacy_left_full_blocks','legacy_left_tail_blocks',
 'legacy_left_nonzero_blocks','legacy_left_zero_tag0_blocks',
 'legacy_left_zero_tag0_full_blocks','legacy_left_zero_tag0_tail_blocks','legacy_left_bits',
 'legacy_up_blocks','legacy_up_full_blocks','legacy_up_tail_blocks','legacy_up_bits',
 'zero_run_tokens','zero_run_blocks','zero_run_bits',
 'coded_blocks_full','coded_blocks_tail',
]
def new_plane(name, pw, ph):
    p = {k: 0 for k in PLANE_FIELDS}; p['plane'] = name; p['width'] = pw; p['height'] = ph; p['samples'] = pw * ph; return p
def note_gap8(p, bits, body, gamma_bits, value_bits, nz, up, tail):
    assert bits == 10 + body and body == gamma_bits + value_bits
    p['gap8_blocks'] += 1; p['gap8_bits'] += bits; p['gap8_header_bits'] += 10
    p['gap8_body_bits'] += body; p['gap8_gamma_bits'] += gamma_bits; p['gap8_value_bits'] += value_bits
    p['gap8_nonzero_samples'] += nz
    if tail: p['gap8_tail_blocks'] += 1; p['gap8_tail_bits'] += bits
    else: p['gap8_full_blocks'] += 1; p['gap8_full_bits'] += bits
    if up: p['gap8_up_blocks'] += 1
    else: p['gap8_left_blocks'] += 1
def decode_gap8_tracked(br, row, above, x, n):
    start = br.pos; nz = 0; gamma_bits = 0; value_bits = 0; unzig = UNZIG
    if above is None: prev = 0 if x == 0 else row[x - 1]
    pos = 0
    while pos < n:
        gs = br.pos; gn = read_gamma(br); gamma_bits += br.pos - gs
        if gn == 0: raise DecodeError('ERR_RUN gamma zero')
        gap = gn - 1
        if gap > n - pos: raise DecodeError('ERR_RUN gap crosses block')
        if gap:
            if above is None: row[x + pos:x + pos + gap] = bytes([prev]) * gap
            else: row[x + pos:x + pos + gap] = above[x + pos:x + pos + gap]
            pos += gap
        if pos == n: break
        u = br.get(8); value_bits += 8
        if u == 0: raise DecodeError('ERR_GRAMMAR zero gap8 value')
        nz += 1; d = unzig[u]
        if above is None: prev = (prev + d) & 255; row[x + pos] = prev
        else: row[x + pos] = (above[x + pos] + d) & 255
        pos += 1
    body = br.pos - start
    assert body == gamma_bits + value_bits, (body, gamma_bits, value_bits)
    return body, gamma_bits, value_bits, nz
def note_legacy_left(p, before, after, tail, tag):
    bits = after - before
    p['legacy_left_blocks'] += 1; p['legacy_left_bits'] += bits
    if tail: p['legacy_left_tail_blocks'] += 1
    else: p['legacy_left_full_blocks'] += 1
    if tag == 0:
        p['legacy_left_zero_tag0_blocks'] += 1
        if tail: p['legacy_left_zero_tag0_tail_blocks'] += 1
        else: p['legacy_left_zero_tag0_full_blocks'] += 1
    else: p['legacy_left_nonzero_blocks'] += 1
def note_legacy_up(p, before, after, tail):
    bits = after - before; p['legacy_up_blocks'] += 1; p['legacy_up_bits'] += bits
    if tail: p['legacy_up_tail_blocks'] += 1
    else: p['legacy_up_full_blocks'] += 1
def decode_coded_row(br, row, above, pw, y, p):
    get = br.get; full = pw // 16; bi = 0
    while bi < full:
        x = bi * 16; before = br.pos; tag = get(4)
        if tag != 15:
            decode_gh(br, tag, row, None, x, 16)
            note_legacy_left(p, before, br.pos, False, tag); p['coded_blocks_full'] += 1; bi += 1; continue
        ext = get(1)
        if ext == 0:
            count = get(8) + 1
            if count > full - bi: raise DecodeError('ERR_RUN RUN crosses row')
            prev = 0 if x == 0 else row[x - 1]; fill = bytes([prev]) * 16
            for r in range(count): row[(bi + r) * 16:(bi + r + 1) * 16] = fill
            p['zero_run_tokens'] += 1; p['zero_run_blocks'] += count; p['zero_run_bits'] += br.pos - before
            p['coded_blocks_full'] += count; bi += count; continue
        inner = get(4)
        if inner == 15:
            pred = get(1)
            if pred == 1 and y == 0: raise DecodeError('ERR_PREFIX first-row UP gap8')
            up = pred == 1
            body, gb, vb, nz = decode_gap8_tracked(br, row, above if up else None, x, 16)
            bits = br.pos - before; note_gap8(p, bits, body, gb, vb, nz, up, False); p['coded_blocks_full'] += 1
            bi += 1; continue
        if y == 0: raise DecodeError('ERR_PREFIX UP on first row')
        decode_gh(br, inner, row, above, x, 16); note_legacy_up(p, before, br.pos, False); p['coded_blocks_full'] += 1
        bi += 1
    x = full * 16; n = pw - x
    if n:
        before = br.pos; tag = get(4)
        if tag == 15:
            ext = get(1)
            if ext == 0: raise DecodeError('ERR_RUN RUN into short tail')
            inner = get(4)
            if inner == 15:
                pred = get(1)
                if pred == 1 and y == 0: raise DecodeError('ERR_PREFIX first-row UP gap8 tail')
                up = pred == 1
                body, gb, vb, nz = decode_gap8_tracked(br, row, above if up else None, x, n)
                bits = br.pos - before; note_gap8(p, bits, body, gb, vb, nz, up, True); p['coded_blocks_tail'] += 1
                return
            if y == 0: raise DecodeError('ERR_PREFIX UP on first row tail')
            decode_gh(br, inner, row, above, x, n); note_legacy_up(p, before, br.pos, True); p['coded_blocks_tail'] += 1; return
        decode_gh(br, tag, row, None, x, n); note_legacy_left(p, before, br.pos, True, tag); p['coded_blocks_tail'] += 1
def analyze_stream(stream, raw):
    w, h, f, hdr, raw_bytes = parse_header(stream)
    cw = (w + 1) // 2; ch = (h + 1) // 2; ys = w * h; cs = cw * ch
    assert raw_bytes == len(raw)
    out = bytearray(raw_bytes)
    offs = (0, ys, ys + cs, ys + 2 * cs); pws = (w, cw, cw, w); phs = (h, ch, ch, h)
    payload = bytes(stream[hdr:len(stream) - 4]); br = BitReader(payload); get = br.get
    planes = []
    for c, name in enumerate('YUVA'):
        pw = pws[c]; ph = phs[c]; base = offs[c]; p = new_plane(name, pw, ph); start = br.pos
        prev = bytearray(pw); y = 0
        while y < ph:
            before = br.pos; b0 = get(1)
            if b0:
                b1 = get(1)
                if b1 == 0:
                    if y == 0: raise DecodeError('ERR_PREFIX REPEAT_RUN on first row')
                    n = read_gamma(br)
                    if n < 1 or n > ph - y: raise DecodeError('ERR_RUN REPEAT_RUN count')
                    fill = bytes(prev) * n; out[base + y * pw:base + (y + n) * pw] = fill
                    p['repeat_runs'] += 1; p['repeat_rows'] += n; p['repeat_bits'] += br.pos - before; y += n; continue
                v = get(8); n = read_gamma(br)
                if n < 1 or n > ph - y: raise DecodeError('ERR_RUN CONST_RUN count')
                fill = bytes([v]) * pw; out[base + y * pw:base + (y + n) * pw] = fill * n; prev = bytearray(fill)
                p['const_runs'] += 1; p['const_rows'] += n; p['const_bits'] += br.pos - before; y += n; continue
            p['row_coded'] += 1; p['row_coded_prefix_bits'] += 1
            row = bytearray(pw)
            decode_coded_row(br, row, prev if y > 0 else None, pw, y, p)
            out[base + y * pw:base + (y + 1) * pw] = row; prev = row; y += 1
        p['bits'] = br.pos - start; planes.append(p)
    total_bits = br.pos; payload_bytes = (total_bits + 7) // 8
    if hdr + payload_bytes + 4 != len(stream): raise DecodeError('ERR_LENGTH/TRAILING')
    pad_bits = payload_bytes * 8 - total_bits
    if pad_bits:
        last = stream[hdr + payload_bytes - 1]
        if (last >> (8 - pad_bits)) != 0: raise DecodeError('ERR_PADDING')
    stored = struct.unpack_from('<I', stream, len(stream) - 4)[0]
    if zlib.crc32(stream[:hdr + payload_bytes]) & 0xFFFFFFFF != stored: raise DecodeError('ERR_CRC')
    return dict(w=w, h=h, flags=f, header_bytes=hdr, total_bytes=len(stream), payload_bits=total_bits,
                payload_bytes=payload_bytes, pad_bits=pad_bits, tail_bytes=4, raw=bytes(out), planes=planes)
def plane_check(p):
    return (p['bits'] == p['row_coded_prefix_bits'] + p['const_bits'] + p['repeat_bits'] + p['legacy_left_bits'] + p['legacy_up_bits'] + p['zero_run_bits'] + p['gap8_bits'])
def main():
    meta = list(csv.DictReader(open(os.path.join(BUILD, 'items14.tsv'), encoding='utf-8', newline=''), delimiter='\t'))
    tool = {r['item']: r for r in csv.DictReader(open(os.path.join(SRC, 'results', 'reencode_check.csv'), encoding='utf-8', newline=''))}
    plane_rows = []; total_rows = []; checks = []; all_ok = True
    for m in meta:
        id = m['id']; w = int(m['width']); h = int(m['height'])
        stream = open(os.path.join(BUILD, 'streams', id + '.qnc2'), 'rb').read()
        raw = open(os.path.join(ROOT, m['yuva']), 'rb').read()
        r = analyze_stream(stream, raw)
        t = tool[id]; issues = []
        if r['raw'] != raw: issues.append('decode_raw_mismatch')
        if r['total_bytes'] != int(t['stream_bytes']): issues.append('total_bytes')
        if r['payload_bits'] != int(t['payload_bits']): issues.append('payload_bits=%d tool=%s' % (r['payload_bits'], t['payload_bits']))
        if r['header_bytes'] != int(t['header_bytes']): issues.append('header_bytes')
        if r['pad_bits'] != int(t['pad_bits']): issues.append('pad_bits')
        pl = {p['plane']: p for p in r['planes']}
        sums = {k: sum(p[k] for p in r['planes']) for k in PLANE_FIELDS if not isinstance(k, str) or k not in ('plane',)}
        sums = {k: sum(p[k] for p in r['planes']) for k in PLANE_FIELDS}
        for k in ('gap8_blocks','gap8_full_blocks','gap8_tail_blocks','gap8_left_blocks','gap8_up_blocks','gap8_nonzero_samples','legacy_up_blocks','const_rows','repeat_rows','const_runs','repeat_runs'):
            if sums[k] != int(t[k]): issues.append('%s=%d tool=%s' % (k, sums[k], t[k]))
        zero_left_full = sums['zero_run_blocks'] + sums['legacy_left_zero_tag0_full_blocks']
        if zero_left_full != int(t['zero_run_blocks']): issues.append('zero_left_full_blocks=%d tool=%s' % (zero_left_full, t['zero_run_blocks']))
        if sums['row_coded'] != int(t['coded_rows']): issues.append('coded_rows=%d tool=%s' % (sums['row_coded'], t['coded_rows']))
        full_covered = sums['gap8_full_blocks'] + sums['legacy_up_full_blocks'] + sums['legacy_left_full_blocks'] + sums['zero_run_blocks']
        tail_covered = sums['gap8_tail_blocks'] + sums['legacy_up_tail_blocks'] + sums['legacy_left_tail_blocks']
        if full_covered != int(t['full_blocks']): issues.append('full_covered=%d tool=%s' % (full_covered, t['full_blocks']))
        if tail_covered != int(t['tail_blocks']): issues.append('tail_covered=%d tool=%s' % (tail_covered, t['tail_blocks']))
        expect_left = sums['legacy_left_nonzero_blocks'] + sums['legacy_left_zero_tag0_tail_blocks']
        if expect_left != int(t['legacy_left_blocks']): issues.append('legacy_left_nonspending=%d tool=%s' % (expect_left, t['legacy_left_blocks']))
        if r['payload_bits'] != sum(p['bits'] for p in r['planes']): issues.append('sum_plane_bits')
        for p in r['planes']:
            if not plane_check(p): issues.append('plane_identity_' + p['plane'])
            if p['gap8_bits'] != p['gap8_header_bits'] + p['gap8_body_bits']: issues.append('gap8_identity_' + p['plane'])
            if p['gap8_body_bits'] != p['gap8_gamma_bits'] + p['gap8_value_bits']: issues.append('gap8_body_identity_' + p['plane'])
            if p['coded_blocks_full'] != p['gap8_full_blocks'] + p['legacy_up_full_blocks'] + p['legacy_left_full_blocks'] + p['zero_run_blocks']: issues.append('full_count_identity_' + p['plane'])
            if p['coded_blocks_tail'] != p['gap8_tail_blocks'] + p['legacy_up_tail_blocks'] + p['legacy_left_tail_blocks']: issues.append('tail_count_identity_' + p['plane'])
        if issues: all_ok = False
        checks.append(dict(item=id, ok=(not issues), issues=issues, bytes=r['total_bytes'], payload_bits=r['payload_bits'],
                           header_bytes=r['header_bytes'], pad_bits=r['pad_bits'], decode_raw_equal=int(r['raw'] == raw)))
        for p in r['planes']:
            row = dict(item=id, plane=p['plane'], width=p['width'], height=p['height'], samples=p['samples'])
            for k in PLANE_FIELDS: row[k] = p[k]
            row['bits_div8_decimal'] = '%.6f' % (p['bits'] / 8.0)
            row['zero_left_full_blocks'] = p['zero_run_blocks'] + p['legacy_left_zero_tag0_full_blocks']
            plane_rows.append(row)
        yuv_bits = sum(pl[k]['bits'] for k in ('Y', 'U', 'V')); a_bits = pl['A']['bits']
        total_rows.append(dict(item=id, width=w, height=h, bytes=r['total_bytes'], header_bytes=r['header_bytes'],
            payload_bits=r['payload_bits'], payload_bytes=r['payload_bytes'], pad_bits=r['pad_bits'], tail_bytes=4,
            Y_bits=pl['Y']['bits'], U_bits=pl['U']['bits'], V_bits=pl['V']['bits'], A_bits=a_bits, yuv_bits=yuv_bits,
            Y_bytes_div8='%.6f' % (pl['Y']['bits'] / 8.0), U_bytes_div8='%.6f' % (pl['U']['bits'] / 8.0),
            V_bytes_div8='%.6f' % (pl['V']['bits'] / 8.0), A_bytes_div8='%.6f' % (a_bits / 8.0),
            yuv_bytes_div8='%.6f' % (yuv_bits / 8.0), A_bit_share='%.6f' % (a_bits / float(r['payload_bits'])),
            yuv_bit_share='%.6f' % (yuv_bits / float(r['payload_bits'])),
            row_coded=sums['row_coded'], const_runs=sums['const_runs'], const_rows=sums['const_rows'],
            repeat_runs=sums['repeat_runs'], repeat_rows=sums['repeat_rows'],
            row_envelope_bits=sums['row_coded_prefix_bits'] + sums['const_bits'] + sums['repeat_bits'],
            const_bits=sums['const_bits'], repeat_bits=sums['repeat_bits'], row_coded_prefix_bits=sums['row_coded_prefix_bits'],
            gap8_blocks=sums['gap8_blocks'], gap8_full_blocks=sums['gap8_full_blocks'], gap8_tail_blocks=sums['gap8_tail_blocks'],
            gap8_left_blocks=sums['gap8_left_blocks'], gap8_up_blocks=sums['gap8_up_blocks'],
            gap8_bits=sums['gap8_bits'], gap8_header_bits=sums['gap8_header_bits'], gap8_body_bits=sums['gap8_body_bits'],
            gap8_gamma_bits=sums['gap8_gamma_bits'], gap8_value_bits=sums['gap8_value_bits'], gap8_nonzero_samples=sums['gap8_nonzero_samples'],
            gap8_full_bits=sums['gap8_full_bits'], gap8_tail_bits=sums['gap8_tail_bits'],
            legacy_left_blocks=sums['legacy_left_blocks'], legacy_left_nonzero_blocks=sums['legacy_left_nonzero_blocks'],
            legacy_left_zero_tag0_blocks=sums['legacy_left_zero_tag0_blocks'], legacy_left_zero_tag0_full_blocks=sums['legacy_left_zero_tag0_full_blocks'],
            legacy_left_zero_tag0_tail_blocks=sums['legacy_left_zero_tag0_tail_blocks'],
            legacy_left_bits=sums['legacy_left_bits'], legacy_up_blocks=sums['legacy_up_blocks'], legacy_up_bits=sums['legacy_up_bits'],
            zero_run_tokens=sums['zero_run_tokens'], zero_run_blocks=sums['zero_run_blocks'], zero_run_bits=sums['zero_run_bits'],
            zero_left_full_blocks=sums['zero_run_blocks'] + sums['legacy_left_zero_tag0_full_blocks'],
            full_blocks_covered=full_covered, tail_blocks_covered=tail_covered))
        print(id, 'OK' if not issues else 'ISSUES ' + ';'.join(issues), 'bits', r['payload_bits'], 'YUV', yuv_bits, 'A', a_bits)
    def write_csv(path, rows):
        with open(path, 'w', encoding='utf-8', newline='') as f:
            wtr = csv.DictWriter(f, fieldnames=list(rows[0].keys())); wtr.writeheader(); wtr.writerows(rows)
    write_csv(os.path.join(SRC, 'results', 'plane_accounting.csv'), plane_rows)
    write_csv(os.path.join(SRC, 'results', 'stream_totals.csv'), total_rows)
    out = dict(schema='qoi-next-alpha12-stream-accounting-v1', items=len(total_rows), all_ok=all_ok, checks=checks)
    with open(os.path.join(SRC, 'results', 'stream_accounting_check.json'), 'w', encoding='utf-8') as f: json.dump(out, f, ensure_ascii=False, indent=1)
    print('ALL_OK', all_ok)
    if not all_ok: sys.exit(1)
if __name__ == '__main__': main()
