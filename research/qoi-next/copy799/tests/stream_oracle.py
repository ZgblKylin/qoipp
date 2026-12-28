"""Independent bit-level QNC2 RGBA stream oracle for copy799.
Decodes candidate and baseline streams without using the C decoder, verifies
raw equality, CRC/padding, and checks the encoder policy at group level.
Also crafts negative streams (COPY_UP on row 0 / row bytes >49152 / bad padding)
and checks all four C decoders via the status tool."""
from pathlib import Path
import csv, hashlib, json, re, struct, subprocess, sys, tempfile, zlib

ROOT = Path(__file__).resolve().parents[4]
SCOPE = Path(__file__).resolve().parents[1]
BUILD = ROOT / 'bin/qoi-next-research/build-copy799'
STATUS = BUILD / 'bin/status'
WTAB = [0, 2, 3, 4, 5, 6, 7, 8]

class Bad(Exception):
    pass

def rows(path, delim=','):
    with open(path, encoding='utf-8-sig', newline='') as fp:
        return list(csv.DictReader(fp, delimiter=delim))

def uleb_read(data, p):
    v = 0
    for i in range(3):
        if p >= len(data):
            raise Bad('truncated uleb')
        b = data[p]; p += 1
        v |= (b & 127) << (7 * i)
        if not (b & 128):
            if i > 0 and b == 0:
                raise Bad('noncanonical uleb')
            if v == 0:
                raise Bad('zero dim')
            if v > 65536:
                raise Bad('dim limit')
            return v, p
    raise Bad('uleb too long')

class Bits:
    def __init__(self, data):
        self.d = data; self.pos = 0
    def get(self, n):
        if n < 0 or n > 32:
            raise Bad('bad get')
        if n == 0:
            return 0
        if self.pos + n > len(self.d) * 8:
            raise Bad('truncated payload')
        v = 0; shift = 0
        while n > 0:
            byte = self.d[self.pos >> 3]
            off = self.pos & 7
            take = min(n, 8 - off)
            v |= ((byte >> off) & ((1 << take) - 1)) << shift
            self.pos += take; shift += take; n -= take
        return v

def unzz(u):
    return -((u >> 1) + 1) if (u & 1) else (u >> 1)

def h4(r, g, b, a):
    return (3 * r + 5 * g + 7 * b + 11 * a) & 63
def h8(v):
    return ((v * 2654435761) & 0xFFFFFFFF) >> 24
def packpx(r, g, b, a):
    return ((r & 255) << 24) | ((g & 255) << 16) | ((b & 255) << 8) | (a & 255)

class State:
    def __init__(self):
        self.color = [0] * 64
        self.tab2 = [0] * 256
        self.hint = bytearray(64)
        self.prev = 0x000000FF
    def note(self, v):
        if v == self.prev:
            return
        r = v >> 24; g = (v >> 16) & 255; b = (v >> 8) & 255; a = v & 255
        self.tab2[h8(v)] = v
        k = h4(r, g, b, a)
        self.color[k] = v
        self.hint[h4(r, g, b, 0)] = k
        self.prev = v

def gpix(rd, s):
    b = rd.get(8)
    pv = s.prev
    pr = pv >> 24; pg = (pv >> 16) & 255; pb = (pv >> 8) & 255; pa = pv & 255
    r, g, bl, a = pr, pg, pb, pa
    top = b >> 6
    if top == 0:
        v = s.color[b & 63]
        r = v >> 24; g = (v >> 16) & 255; bl = (v >> 8) & 255; a = v & 255
    elif top == 1:
        r = (pr + ((b >> 4) & 3) - 2) & 255
        g = (pg + ((b >> 2) & 3) - 2) & 255
        bl = (pb + (b & 3) - 2) & 255
    elif top == 2:
        t = rd.get(8)
        dg = (b & 63) - 32
        r = (pr + dg + ((t >> 4) & 15) - 8) & 255
        g = (pg + dg) & 255
        bl = (pb + dg + (t & 15) - 8) & 255
    else:
        if b == 0xFE or b == 0xFF:
            t = rd.get(24)
            r = t & 255; g = (t >> 8) & 255; bl = (t >> 16) & 255
            if b == 0xFF:
                a = rd.get(8)
        elif 0xC0 <= b <= 0xDF:
            hi = rd.get(1); da = rd.get(8)
            v = s.color[(b & 31) | (hi << 5)]
            r = v >> 24; g = (v >> 16) & 255; bl = (v >> 8) & 255; a = da & 255
        elif 0xE0 <= b <= 0xEF:
            hi = rd.get(4)
            idx = (b & 15) | (hi << 4)
            v = s.tab2[idx]
            if idx != h8(v):
                raise Bad('bad INDEX2 hash')
            r = v >> 24; g = (v >> 16) & 255; bl = (v >> 8) & 255; a = v & 255
        else:
            raise Bad('grammar literal 0x%02X' % b)
    v = packpx(r, g, bl, a)
    if v != s.prev:
        s.tab2[h8(v)] = v
    s.color[h4(r, g, bl, a)] = v
    s.prev = v
    return (r, g, bl, a)

def decode_rgba(data, expect_raw=None, audit=False, want_row0_bits=False):
    if len(data) < 9 or data[:4] != b'QNC2':
        raise Bad('magic/size')
    flags = data[4]
    if flags != 0x24:
        raise Bad('not RGBA flags')
    w, p = uleb_read(data, 5)
    h, p = uleb_read(data, p)
    header = p
    payload = data[p:-4]
    stored = struct.unpack('<I', data[-4:])[0]
    if (zlib.crc32(data[:-4]) & 0xFFFFFFFF) != stored:
        raise Bad('crc')
    rd = Bits(payload)
    s = State()
    out = bytearray(w * h * 4)
    rowbytes = w * 4
    groups_by_row = []
    stats = {'gw': 0, 'run': 0, 'mask': 0, 'copy': 0, 'tail': 0,
             'copy_policy': 0, 'policy_bad': [], 'fallback_short': 0}
    row0_bits = None
    for y in range(h):
        x = 0
        rowg = []
        while x < w:
            left = w - x
            mode = 4 if left < 8 else 0
            if left >= 8:
                while mode < 3:
                    if rd.get(1) == 0:
                        break
                    mode += 1
            if mode == 0:
                widths = [WTAB[rd.get(3)] for _ in range(4)]
                prev_before = s.prev
                pxs = []
                for k in range(8):
                    d = [unzz(rd.get(widths[j])) if widths[j] else 0 for j in range(4)]
                    d[0] = (d[0] + d[1]) & 255
                    d[2] = (d[2] + d[1]) & 255
                    if x == 0 and k == 0:
                        prevpx = (0, 0, 0, 0)
                    else:
                        o = ((y * w) + (x + k - 1)) * 4
                        prevpx = tuple(out[o:o + 4])
                    px = tuple((d[j] + prevpx[j]) & 255 for j in range(4))
                    pxs.append(px)
                    o = ((y * w) + (x + k)) * 4
                    out[o:o + 4] = bytes(px)
                    s.note(packpx(*px))
                stats['gw'] += 1
                rowg.append({'y': y, 'x': x, 'mode': 'GW', 'px': pxs, 'prev_before': prev_before, 'allprev': False})
                x += 8
            elif mode == 1:
                bits = rd.get(8)
                ng = bits + 1
                n = 8 * ng
                if n > left:
                    raise Bad('run overflows row')
                prev_before = s.prev
                prevpx = ((prev_before >> 24) & 255, (prev_before >> 16) & 255, (prev_before >> 8) & 255, prev_before & 255)
                for k in range(n):
                    o = ((y * w) + (x + k)) * 4
                    out[o:o + 4] = bytes(prevpx)
                for gg in range(ng):
                    rowg.append({'y': y, 'x': x + 8 * gg, 'mode': 'RUN', 'px': [prevpx] * 8,
                                 'prev_before': prev_before, 'allprev': True})
                stats['run'] += 1
                x += n
            elif mode == 2:
                mask = rd.get(8)
                prev_before = s.prev
                pxs = []
                for k in range(8):
                    if mask & 1:
                        px = gpix(rd, s)
                    else:
                        pv = s.prev
                        px = ((pv >> 24) & 255, (pv >> 16) & 255, (pv >> 8) & 255, pv & 255)
                    mask >>= 1
                    pxs.append(px)
                    o = ((y * w) + (x + k)) * 4
                    out[o:o + 4] = bytes(px)
                    s.note(packpx(*px))
                stats['mask'] += 1
                rowg.append({'y': y, 'x': x, 'mode': 'MASK', 'px': pxs, 'prev_before': prev_before, 'allprev': False})
                x += 8
            elif mode == 3:
                if y == 0 or rowbytes > 49152:
                    raise Bad('COPY_UP forbidden y=%d row=%d' % (y, rowbytes))
                prev_before = s.prev
                o = (y * w + x) * 4
                src = o - rowbytes
                out[o:o + 32] = out[src:src + 32]
                pxs = []
                for k in range(8):
                    px = tuple(out[o + 4 * k:o + 4 * k + 4])
                    pxs.append(px)
                    s.note(packpx(*px))
                stats['copy'] += 1
                rowg.append({'y': y, 'x': x, 'mode': 'COPY', 'px': pxs, 'prev_before': prev_before,
                             'allprev': all(packpx(*px) == prev_before for px in pxs)})
                x += 8
            else:
                bit = rd.get(1)
                mask = 0 if bit else 1
                if mask:
                    px = gpix(rd, s)
                else:
                    pv = s.prev
                    px = ((pv >> 24) & 255, (pv >> 16) & 255, (pv >> 8) & 255, pv & 255)
                o = (y * w + x) * 4
                out[o:o + 4] = bytes(px)
                stats['tail'] += 1
                x += 1
        groups_by_row.append(rowg)
        if y == 0:
            row0_bits = rd.pos
    need = (rd.pos + 7) // 8
    if need != len(payload):
        raise Bad('trailing/truncated payload need=%d have=%d' % (need, len(payload)))
    if (rd.pos & 7) and (payload[-1] >> (rd.pos & 7)) != 0:
        raise Bad('nonzero padding')
    if expect_raw is not None and bytes(out) != expect_raw:
        raise Bad('raw mismatch')
    # Policy audit (candidate): for each maximal allprev group segment, expected chunks.
    if audit:
        for rowg in groups_by_row:
            i = 0
            while i < len(rowg):
                if not rowg[i]['allprev']:
                    i += 1
                    continue
                j = i
                while j < len(rowg) and rowg[j]['allprev']:
                    j += 1
                seg = rowg[i:j]
                L = len(seg)
                # eligibility per group against the previous row
                ups = []
                for g in seg:
                    ok = False
                    if g['y'] > 0 and rowbytes <= 49152:
                        o = (g['y'] * w + g['x']) * 4
                        above = out[o - rowbytes:o - rowbytes + 32]
                        gb = out[o:o + 32]
                        ok = (gb == above)
                    ups.append(ok)
                expected = []
                pos = 0
                while L - pos > 256:
                    expected += ['RUN'] * 256
                    pos += 256
                rem = L - pos
                if rem >= 4:
                    expected += ['RUN'] * rem
                elif rem >= 1:
                    eligible = all(ups[pos:pos + rem])
                    expected += ['COPY' if eligible else 'RUN'] * rem
                    if not eligible:
                        stats['fallback_short'] += 1
                actual = [g['mode'] for g in seg]
                if actual != expected:
                    stats['policy_bad'].append({'y': seg[0]['y'], 'x': seg[0]['x'], 'L': L,
                                                'actual': actual, 'expected': expected,
                                                'ups': ups})
                for g in seg:
                    if g['mode'] == 'COPY':
                        stats['copy_policy'] += 1
                i = j
    return {'flags': flags, 'w': w, 'h': h, 'raw': bytes(out), 'payload_bytes': len(payload),
            'bits_used': rd.pos, 'header': header, 'row0_bits': row0_bits, 'stats': stats,
            'groups_by_row': groups_by_row}

def collect_items():
    items = []
    raw_inputs = {r['item']: r for r in rows(ROOT / 'research/qoi-next/rgba11/results/raw_inputs.csv')}
    for r in rows(ROOT / 'research/qoi-next/rgba11/results/comparison.csv'):
        if r['profile'] != 'b8':
            continue
        ri = raw_inputs[r['item']]
        items.append((r['item'], r['group3'], int(r['width']), int(r['height']), ROOT / ri['raw_path'], ri['raw_sha256']))
    r11_items = {r['id']: r for r in rows(ROOT / 'research/qoi-next/round11-newdata/results/r11_items.csv')}
    for r in rows(ROOT / 'research/qoi-next/round11-newdata/results/r11_candidates_actual.csv'):
        ri = r11_items[r['id']]
        items.append((r['id'], 'new25', int(r['width']), int(r['height']),
                      ROOT / ('bin/qoi-next-research/build-round11-newdata/raw/%s/rgba32.raw' % r['id']), ri['rgba32_sha256']))
    r12_items = {r['id']: r for r in rows(ROOT / 'research/qoi-next/round12-newdata/results/r12_items.csv')}
    for r in rows(ROOT / 'research/qoi-next/round12-newdata/results/r12_candidates_actual.csv'):
        ri = r12_items[r['id']]
        items.append((r['id'], 'new4', int(r['width']), int(r['height']),
                      ROOT / ('bin/qoi-next-research/build-round12-newdata/raw/%s/rgba32.raw' % r['id']), ri['rgba32_sha256']))
    assert len(items) == 148
    return items

def audit_actual():
    out_rows = []
    totals = {'items': 0, 'copy_policy': 0, 'copy_policy_items': 0, 'policy_bad': 0, 'fallback_short': 0,
              'base_items': 0, 'base_bad': 0, 'candidate_bad': 0}
    for item, group, w, h, rawpath, rawsha in collect_items():
        raw = rawpath.read_bytes()
        assert hashlib.sha256(raw).hexdigest() == rawsha
        cdata = (BUILD / 'streams/copy' / (item + '.qnc2')).read_bytes()
        bdata = (BUILD / 'streams/base' / (item + '.qnc2')).read_bytes()
        crow = {'item': item, 'group': group}
        try:
            cd = decode_rgba(cdata, expect_raw=raw, audit=True)
            crow['copy_decode'] = 1
            crow['gw_groups'] = cd['stats']['gw']
            crow['mask_groups'] = cd['stats']['mask']
            crow['copy_groups'] = cd['stats']['copy']
            crow['copy_policy_groups'] = cd['stats']['copy_policy']
            crow['policy_bad'] = len(cd['stats']['policy_bad'])
            crow['fallback_short'] = cd['stats']['fallback_short']
            totals['copy_policy'] += cd['stats']['copy_policy']
            totals['copy_policy_items'] += int(cd['stats']['copy_policy'] > 0)
            totals['fallback_short'] += cd['stats']['fallback_short']
            if cd['stats']['policy_bad']:
                totals['policy_bad'] += 1
                print('POLICY BAD', item, cd['stats']['policy_bad'][:3], flush=True)
        except Bad as e:
            crow['copy_decode'] = 0; totals['candidate_bad'] += 1
            print('CANDIDATE BAD', item, e, flush=True)
            raise
        try:
            bd = decode_rgba(bdata, expect_raw=raw, audit=False)
            crow['base_decode'] = 1
            crow['base_gw'] = bd['stats']['gw']; crow['base_mask'] = bd['stats']['mask']; crow['base_copy'] = bd['stats']['copy']
            totals['base_items'] += 1
        except Bad as e:
            crow['base_decode'] = 0; totals['base_bad'] += 1
            print('BASE BAD', item, e, flush=True)
            raise
        out_rows.append(crow)
        totals['items'] += 1
    return out_rows, totals

def status_of(path):
    r = subprocess.run([str(STATUS), str(path)], check=True, capture_output=True, text=True)
    m = re.search(r'parse base=(\d+) copy=(\d+) indep=(\d+) old873=(\d+) decode base=(\d+) copy=(\d+) indep=(\d+) old873=(\d+)', r.stdout)
    if not m:
        raise RuntimeError('bad status output: ' + r.stdout)
    return [int(x) for x in m.groups()]

def bits_to_bytes(bitlist):
    b = bytearray((len(bitlist) + 7) // 8)
    for i, bit in enumerate(bitlist):
        if bit:
            b[i >> 3] |= 1 << (i & 7)
    return bytes(b)

def make_stream(w, h, payload, flags=0x24):
    hdr = bytearray(b'QNC2' + bytes([flags]))
    for v in (w, h):
        while True:
            byte = v & 127; v >>= 7
            if v:
                byte |= 128
            hdr.append(byte)
            if not v:
                break
    body = bytes(hdr) + payload
    return body + struct.pack('<I', zlib.crc32(body) & 0xFFFFFFFF)

def craft_negative():
    nd = BUILD / 'negative_streams'
    nd.mkdir(parents=True, exist_ok=True)
    results = {}
    # 1) first-row COPY_UP (8x1 RGBA): payload 111 + padding.
    p = bytes([0x07])
    s = make_stream(8, 1, p)
    (nd / 'copy_first_row.qnc2').write_bytes(s)
    st = status_of(nd / 'copy_first_row.qnc2')
    results['copy_first_row'] = {'status': st, 'expect_decode': 14}
    assert st[0] == st[1] == st[2] == st[3] == 0 and st[4] == st[5] == st[6] == st[7] == 14, st
    # 2) COPY_UP on row 1 when row bytes 12289*4=49156 > 49152.
    w, h = 12289, 2
    raw = bytearray(w * h * 4)
    for y in range(h):
        for x in range(w):
            o = (y * w + x) * 4
            if x < 8 or x == w - 1:
                raw[o:o + 4] = bytes([10, 20, 30, 40])
            else:
                raw[o:o + 4] = bytes([(x + y) % 251, (x * 3 + y) % 253, (x * 7 + y) % 255, 255])
    rawp = nd / 'row_over_hist.raw'
    rawp.write_bytes(raw)
    base_stream = nd / 'row_over_hist_base.qnc2'
    subprocess.run([str(BUILD / 'bin/qnref_base'), 'encode', 'rgba', str(w), str(h), str(rawp), str(base_stream)],
                   check=True, stdout=subprocess.DEVNULL)
    bdata = base_stream.read_bytes()
    bd = decode_rgba(bdata, expect_raw=bytes(raw), audit=False)
    payload = bdata[bd['header']:-4]
    row0_bits = bd['row0_bits']
    assert row0_bits is not None
    bits = []
    for i in range(row0_bits):
        bits.append((payload[i >> 3] >> (i & 7)) & 1)
    bits += [1, 1, 1]
    newpayload = bits_to_bytes(bits)
    s = make_stream(w, h, newpayload)
    (nd / 'copy_row_over_hist.qnc2').write_bytes(s)
    st = status_of(nd / 'copy_row_over_hist.qnc2')
    results['copy_row_over_hist'] = {'status': st, 'row_bytes': w * 4, 'row0_bits': row0_bits, 'expect_decode': 14}
    assert st[0] == st[1] == st[2] == st[3] == 0 and st[4] == st[5] == st[6] == st[7] == 14, st
    # 3) Nonzero padding: find a valid candidate stream with unused high bits.
    pad_done = False
    for item, group, w2, h2, rawpath, rawsha in collect_items():
        data = (BUILD / 'streams/copy' / (item + '.qnc2')).read_bytes()
        d = decode_rgba(data, audit=False)
        pad = (-d['bits_used']) % 8
        if pad > 0:
            hdr = d['header']
            plen = d['payload_bytes']
            m = bytearray(data)
            last = hdr + plen - 1
            m[last] |= ((1 << pad) - 1) << (8 - pad)
            body = bytes(m[:-4])
            m[-4:] = struct.pack('<I', zlib.crc32(body) & 0xFFFFFFFF)
            (nd / 'bad_padding.qnc2').write_bytes(bytes(m))
            st = status_of(nd / 'bad_padding.qnc2')
            results['bad_padding'] = {'item': item, 'pad_bits': pad, 'status': st, 'expect_decode': 11}
            assert st[0] == st[1] == st[2] == st[3] == 0 and st[4] == st[5] == st[6] == st[7] == 11, st
            pad_done = True
            break
    assert pad_done, 'no stream with pad bits found'
    (SCOPE / 'negative_crafted.json').write_text(json.dumps(results, indent=2) + '\n')
    return results

def main():
    out_rows, totals = audit_actual()
    fields = ['item', 'group', 'copy_decode', 'base_decode', 'gw_groups', 'mask_groups', 'copy_groups',
              'copy_policy_groups', 'policy_bad', 'fallback_short', 'base_gw', 'base_mask', 'base_copy']
    with open(SCOPE / 'oracle_stats.csv', 'w', newline='') as fp:
        w = csv.DictWriter(fp, fieldnames=fields)
        w.writeheader()
        for r in out_rows:
            w.writerow(r)
    neg = craft_negative()
    summary = {'totals': totals, 'oracle_decode_ok': totals['items'] == 148 and totals['base_items'] == 148 and
               totals['candidate_bad'] == 0 and totals['base_bad'] == 0,
               'policy_ok': totals['policy_bad'] == 0, 'negative': neg}
    (SCOPE / 'oracle_summary.json').write_text(json.dumps(summary, indent=2) + '\n')
    print(json.dumps(summary, indent=2))
    assert summary['oracle_decode_ok'] and summary['policy_ok']
    print('ORACLE DONE')

if __name__ == '__main__':
    main()
