#!/usr/bin/env python3
"""Generate bench-only QNC2 probe headers from the read-only copy799 reference."""
from pathlib import Path
import hashlib, json

ROOT = Path(__file__).resolve().parents[3]
SRC = ROOT / 'research/qoi-next/copy799/qoi_next.h'
OUT = ROOT / 'bin/qoi-next-research/build-perf14/probes'

def replace_once(s, old, new):
    if s.count(old) != 1:
        raise SystemExit(f'expected one match, got {s.count(old)}: {old[:80]!r}')
    return s.replace(old, new, 1)

def crc_table():
    vals = []
    for i in range(256):
        c = i
        for _ in range(8):
            c = (c >> 1) ^ (0xEDB88320 if c & 1 else 0)
        vals.append(c)
    rows = []
    for j in range(0, 256, 8):
        rows.append('        ' + ', '.join(f'0x{x:08X}u' for x in vals[j:j+8]) + ',')
    return '\n'.join(rows)

CRC = '''static uint32_t qn_crc32(const uint8_t *p, size_t n) {
    static const uint32_t table[256] = {
__TABLE__
    };
    uint32_t c = 0xFFFFFFFFu;
    while (n--) c = table[(c ^ *p++) & 255u] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
'''

READER = '''    byte = r->pos >> 3; shift = (int)(r->pos & 7u);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    if (byte + 8u <= (r->bits >> 3)) {
        memcpy(&v, r->d + byte, 8);
    } else
#endif
    {
        uint64_t avail = (r->bits >> 3) - byte;
        int need = (n + shift + 7) >> 3;
        if ((uint64_t)need > avail) need = (int)avail;
        for (i = 0; i < need; i++) v |= (uint64_t)r->d[byte + (uint64_t)i] << (8 * i);
    }
'''

PRUNED_BLOCK = '''static void qn_block(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t x, int n, const uint8_t *ul, int gap8) {
    QnPlan lp = qn_plan(ul, n), pu;
    uint8_t uu[16];
    unsigned gl = 0, gu = 0, best = (unsigned)lp.bits;
    int useup = 0, have_gl = 0, have_gu = 0, pred_up = 0;
    if (gap8) {
        QN_STAT(0); QN_STAT(1);
        if (10u + 9u * lp.nz < (unsigned)lp.bits) {
            gl = qn_gap(NULL, ul, n); have_gl = 1; QN_STAT(3);
        } else QN_STAT(2);
    }
    if (up) {
        for (int i = 0; i < n; i++) uu[i] = (uint8_t)qn_zz((unsigned)((int)cur[x + (uint32_t)i] - (int)up[x + (uint32_t)i]));
        pu = qn_plan(uu, n);
        useup = pu.bits + 5 < lp.bits;
        best = (unsigned)(useup ? pu.bits + 5 : lp.bits);
        if (gap8) {
            QN_STAT(4);
            if (10u + 9u * pu.nz < best) {
                gu = qn_gap(NULL, uu, n); have_gu = 1; QN_STAT(6);
                pred_up = have_gl ? (int)(gu < gl) : 1;
            } else QN_STAT(5);
        }
    }
    if (gap8 && (have_gl || have_gu)) {
        unsigned gb = pred_up ? gu : gl;
        if (10u + gb < best) {
            QN_STAT(7);
            qn_put(w, 15, 4); qn_put(w, 1, 1); qn_put(w, 15, 4); qn_put(w, pred_up, 1);
            qn_gap(w, pred_up ? uu : ul, n);
            return;
        }
    }
    if (useup) {
        qn_put(w, 15, 4); qn_put(w, 1, 1);
        qn_gh_put(w, uu, n, pu);
        return;
    }
    qn_gh_put(w, ul, n, lp);
}
'''

INTO = '''int qoi_next_encode_into(const void *pixels, const qoi_next_desc *d, uint8_t *out_stream, size_t out_cap, size_t *out_size) {
    QnBW w;
    uint8_t lf, tail[4];
    int ok;
    uint64_t raw;
    if (!pixels || !d || !out_stream || !out_size) return QOI_NEXT_ERR_ARG;
    if (d->width == 0 || d->height == 0) return QOI_NEXT_ERR_DIMENSIONS;
    if (d->width > 65536u || d->height > 65536u) return QOI_NEXT_ERR_LIMIT;
    if (d->format >= 4u) return QOI_NEXT_ERR_FLAGS;
    if (d->flags > QOI_NEXT_ROW_RUN || (d->flags == QOI_NEXT_ROW_RUN) != (d->format == QOI_NEXT_YUVA420P)) return QOI_NEXT_ERR_FLAGS;
    if (!qn_raw_size(d->format, d->width, d->height, &raw)) return QOI_NEXT_ERR_LIMIT;
    lf = qn_layout_flags[d->format];
    memset(&w, 0, sizeof w);
    w.p = out_stream; w.cap = out_cap; w.fixed = 1;
    qn_raw(&w, (const uint8_t *)"QNC2", 4);
    qn_raw(&w, &lf, 1);
    qn_leb_put(&w, d->width);
    qn_leb_put(&w, d->height);
    if (w.err) goto bad;
    if (d->format == QOI_NEXT_RGB || d->format == QOI_NEXT_RGBA)
        ok = qn_rgb_put(&w, (const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_RGBA ? 4 : 3);
    else
        ok = qn_yuv_put(&w, (const uint8_t *)pixels, d->width, d->height, d->format == QOI_NEXT_YUVA420P ? 4 : 3, d->flags == QOI_NEXT_ROW_RUN);
    if (w.have) qn_put(&w, 0, 8 - (int)w.have);
    if (!ok || w.err) goto bad;
    qn_wr32(tail, qn_crc32(w.p, w.n));
    if (!qn_raw(&w, tail, 4)) goto bad;
    *out_size = w.n;
    return QOI_NEXT_OK;
bad:
    return QOI_NEXT_ERR_CAPACITY;
}
int qoi_next_decode_into(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void *out_pixels, size_t out_cap, size_t *out_size) {
    qoi_next_header h;
    QnBR br;
    uint8_t *out;
    uint64_t raw, payload_bytes, need;
    int r, ok;
    if (!stream || !d || !out_pixels || !out_size) return QOI_NEXT_ERR_ARG;
    memset(d, 0, sizeof *d); *out_size = 0;
    r = qoi_next_parse_header(stream, size, &h);
    if (r != QOI_NEXT_OK) return r;
    if (out_format != QOI_NEXT_KEEP && out_format != h.format) return QOI_NEXT_ERR_ARG;
    if (size < h.header_size + 4u) return QOI_NEXT_ERR_TRUNCATED;
    payload_bytes = (uint64_t)(size - h.header_size - 4u);
    if (payload_bytes == 0 || payload_bytes > 0x1FFFFFFFFFFFFFFFull) return QOI_NEXT_ERR_LIMIT;
    if (!qn_raw_size(h.format, h.width, h.height, &raw)) return QOI_NEXT_ERR_LIMIT;
    if ((uint64_t)out_cap < raw) return QOI_NEXT_ERR_CAPACITY;
    out = (uint8_t *)out_pixels;
    br.d = stream + h.header_size; br.bits = payload_bytes * 8u; br.pos = 0; br.code = 0;
    if (h.format == QOI_NEXT_RGB || h.format == QOI_NEXT_RGBA)
        ok = qn_rgb_get(&br, out, h.width, h.height, h.format == QOI_NEXT_RGBA ? 4 : 3);
    else
        ok = qn_yuv_get(&br, out, h.width, h.height, h.format == QOI_NEXT_YUVA420P ? 4 : 3, h.flags == QOI_NEXT_ROW_RUN);
    if (!ok) return br.code ? br.code : QOI_NEXT_ERR_BITS;
    need = (br.pos + 7u) / 8u;
    if (need != payload_bytes) return need < payload_bytes ? QOI_NEXT_ERR_TRAILING : QOI_NEXT_ERR_TRUNCATED;
    if ((br.pos & 7u) != 0u && (stream[h.header_size + (size_t)payload_bytes - 1u] >> (br.pos & 7u)) != 0u) return QOI_NEXT_ERR_PADDING;
    if (qn_crc32(stream, size - 4u) != qn_rd32(stream + size - 4u)) return QOI_NEXT_ERR_CRC;
    d->width = h.width; d->height = h.height; d->format = h.format; d->colorspace = 0; d->flags = h.flags;
    *out_size = (size_t)raw;
    return QOI_NEXT_OK;
}
'''

def add_into(src):
    s = src
    s = replace_once(s, 'typedef struct { uint8_t *p; size_t n, cap; uint64_t acc; unsigned have; int err; } QnBW;',
                     'typedef struct { uint8_t *p; size_t n, cap; uint64_t acc; unsigned have; int err, fixed; } QnBW;')
    s = replace_once(s, '    if (w->cap - w->n >= extra) return 1;\n    size_t cap = w->cap ? w->cap : 256;',
                     '    if (w->cap - w->n >= extra) return 1;\n    if (w->fixed) { w->err = 1; return 0; }\n    size_t cap = w->cap ? w->cap : 256;')
    s = replace_once(s, 'int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);',
                     'int qoi_next_decode(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void **out_pixels);\nint qoi_next_encode_into(const void *pixels, const qoi_next_desc *d, uint8_t *out_stream, size_t out_cap, size_t *out_size);\nint qoi_next_decode_into(const uint8_t *stream, size_t size, qoi_next_desc *d, uint32_t out_format, void *out_pixels, size_t out_cap, size_t *out_size);')
    s = replace_once(s, '#endif /* QOI_NEXT_IMPLEMENTATION */', INTO + '#endif /* QOI_NEXT_IMPLEMENTATION */')
    return s

def base_common(src):
    s = src
    s = replace_once(s, '#include <string.h>',
                     '#include <string.h>\n#ifdef QN_PROBE_COUNTERS\nstatic uint64_t qn_pstat[8];\n#define QN_STAT(i) (qn_pstat[(i)]++)\n#else\n#define QN_STAT(i) ((void)0)\n#endif')
    crc = CRC.replace('__TABLE__', crc_table())
    i = s.index('static uint32_t qn_crc32')
    j = s.index('static int qn_grow', i)
    s = s[:i] + crc + '\n' + s[j:]
    old_loop = '''    byte = r->pos >> 3; shift = (int)(r->pos & 7u);
    for (i = 0; i < 5; i++) {
        if (byte + (uint64_t)i >= (r->bits >> 3)) break;
        v |= (uint64_t)r->d[byte + (uint64_t)i] << (8 * i);
    }
'''
    s = replace_once(s, old_loop, READER)
    s = replace_once(s, '        for (int k = 0; k < 6; k++) sums[k] += (int)(v >> k);',
                     '        sums[0] += (int)(v >> 0); sums[1] += (int)(v >> 1); sums[2] += (int)(v >> 2);\n        sums[3] += (int)(v >> 3); sums[4] += (int)(v >> 4); sums[5] += (int)(v >> 5);')
    s = replace_once(s, 'typedef struct { int tag, bits; } QnPlan;', 'typedef struct { int tag, bits; unsigned nz; } QnPlan;')
    s = replace_once(s, '    QnPlan p;', '    QnPlan p = {0, 0, 0};')
    s = replace_once(s, '        m |= v;\n', '        m |= v;\n        p.nz += (v != 0);\n')
    return s

def main():
    src = SRC.read_text(encoding='utf-8')
    refpre = add_into(src)
    common = add_into(base_common(src))
    i = common.index('static void qn_block(')
    j = common.index('static void qn_row_put', i)
    pruned = common[:i] + PRUNED_BLOCK + '\n' + common[j:]
    nogap = replace_once(common, 'static void qn_block(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t x, int n, const uint8_t *ul, int gap8) {',
                         'static void qn_block(QnBW *w, const uint8_t *cur, const uint8_t *up, uint32_t x, int n, const uint8_t *ul, int gap8) {\n    gap8 = 0;')
    OUT.mkdir(parents=True, exist_ok=True)
    files = {'refpre': refpre, 'common': common, 'pruned': pruned, 'nogap': nogap}
    meta = {'source': 'research/qoi-next/copy799/qoi_next.h', 'source_sha256': hashlib.sha256(src.encode()).hexdigest(), 'variants': {}}
    for name, text in files.items():
        p = OUT / name / 'qoi_next.h'
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(text, encoding='utf-8', newline='\n')
        meta['variants'][name] = {'file': str(p.relative_to(ROOT)).replace('\\','/'), 'sha256': hashlib.sha256(text.encode()).hexdigest(), 'physical_lines': len(text.splitlines())}
    (OUT / 'probe_headers.json').write_text(json.dumps(meta, indent=2) + '\n', encoding='utf-8')
    print(json.dumps(meta, indent=2))

if __name__ == '__main__':
    main()