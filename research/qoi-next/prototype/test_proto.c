/* QOI Next 原型自测：独立于编解码器实现的布局读写与测试驱动。 */
#include "qoi_next_proto.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_checks = 0;
static int g_fails = 0;

#define CHECK(cond, ...) do { \
    g_checks++; \
    if (!(cond)) { \
        g_fails++; \
        fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
        fprintf(stderr, __VA_ARGS__); \
        fprintf(stderr, "\n"); \
    } \
} while (0)

#define REQUIRE(cond, ...) do { \
    g_checks++; \
    if (!(cond)) { \
        g_fails++; \
        fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
        fprintf(stderr, __VA_ARGS__); \
        fprintf(stderr, "\n"); \
        return 1; \
    } \
} while (0)

static uint64_t g_rng = 0x9E3779B97F4A7C15ULL;

static uint32_t rng_u32(void)
{
    uint64_t x = g_rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    g_rng = x;
    return (uint32_t)((x * 2685821657736338717ULL) >> 32);
}

static uint8_t rng_u8(void)
{
    return (uint8_t)(rng_u32() >> 24);
}

typedef struct tf {
    int model, layout, sampling, alpha, order, channels;
    int perm[4];
} tf;

static const uint8_t test_rgb_perms[32][4] = {
    {0xFF, 0xFF, 0xFF, 0xFF},
    {2, 1, 0, 0xFF}, {2, 1, 0, 3}, {0, 1, 2, 0xFF}, {0, 1, 2, 3},
    {3, 0, 1, 2}, {3, 2, 1, 0}, {0, 2, 1, 0xFF}, {1, 0, 2, 0xFF},
    {1, 2, 0, 0xFF}, {2, 0, 1, 0xFF}, {3, 0, 2, 1}, {3, 1, 0, 2},
    {3, 1, 2, 0}, {3, 2, 0, 1}, {0, 3, 1, 2}, {0, 3, 2, 1},
    {1, 3, 0, 2}, {1, 3, 2, 0}, {2, 3, 0, 1}, {2, 3, 1, 0},
    {0, 1, 3, 2}, {0, 2, 3, 1}, {1, 0, 3, 2}, {1, 2, 3, 0},
    {2, 0, 3, 1}, {2, 1, 3, 0}, {0, 2, 1, 3}, {1, 0, 2, 3},
    {1, 2, 0, 3}, {2, 0, 1, 3}, {0xFF, 0xFF, 0xFF, 0xFF}
};

static int tf_parse(uint32_t f, tf *out)
{
    int i;
    memset(out, 0, sizeof *out);
    if (f > 0xFFu) return 0;
    if ((f & 0x80u) == 0u) {
        uint32_t layout = (f >> 5) & 3u;
        uint32_t order = f & 31u;
        if (layout != 0u && layout != 2u) return 0;
        if (order < 1u || order > 30u) return 0;
        out->model = 0;
        out->layout = layout == 0u ? 0 : 2;
        out->sampling = 0;
        out->order = (int)order;
        for (i = 0; i < 4; ++i) out->perm[i] = test_rgb_perms[order][i];
        out->alpha = out->perm[3] != 0xFF;
        out->channels = out->alpha ? 4 : 3;
        return 1;
    }
    {
        uint32_t layout = (f >> 5) & 3u;
        uint32_t sampling = (f >> 3) & 3u;
        uint32_t alpha = (f >> 2) & 1u;
        uint32_t order = f & 3u;
        if (layout == 3u || sampling == 3u) return 0;
        if (alpha) {
            if (layout == 0u && sampling != 0u) return 0;
            if (order > 1u) return 0;
        } else if (layout == 0u) {
            if (sampling == 0u && order > 1u) return 0;
            if (sampling == 1u && order > 3u) return 0;
            if (sampling == 2u && order > 1u) return 0;
        } else if (order > 1u) {
            return 0;
        }
        out->model = 1;
        out->layout = (int)layout;
        out->sampling = (int)sampling;
        out->alpha = (int)alpha;
        out->order = (int)order;
        out->channels = 3;
        return 1;
    }
}

static int t_cw(int w, int sampling) { return sampling == 0 ? w : (w + 1) / 2; }
static int t_ch(int h, int sampling) { return sampling == 2 ? (h + 1) / 2 : h; }

typedef struct timg {
    qn_desc d;
    tf f;
    int np;
    size_t rb[5];
    size_t rows[5];
    int pad;
} timg;

static int t_shape(const tf *f, int w, int h, int *np, size_t rb[5], size_t rows[5])
{
    int i, n = 0;
    int cw = t_cw(w, f->sampling), ch = t_ch(h, f->sampling);
    for (i = 0; i < 5; ++i) { rb[i] = 0; rows[i] = 0; }
    if (f->model == 0) {
        if (f->layout == 0) {
            rb[0] = (size_t)w * (size_t)f->channels;
            rows[0] = (size_t)h;
            n = 1;
        } else {
            for (i = 0; i < f->channels; ++i) { rb[i] = (size_t)w; rows[i] = (size_t)h; }
            n = f->channels;
        }
        *np = n;
        return 0;
    }
    if (f->layout == 2) {
        rb[0] = (size_t)w; rows[0] = (size_t)h;
        rb[1] = (size_t)cw; rows[1] = (size_t)ch;
        rb[2] = (size_t)cw; rows[2] = (size_t)ch;
        n = 3;
        if (f->alpha) { rb[3] = (size_t)w; rows[3] = (size_t)h; n = 4; }
    } else if (f->layout == 1) {
        rb[0] = (size_t)w; rows[0] = (size_t)h;
        rb[1] = (size_t)cw * 2u; rows[1] = (size_t)ch;
        n = 2;
        if (f->alpha) { rb[2] = (size_t)w; rows[2] = (size_t)h; n = 3; }
    } else {
        if (f->sampling == 0) rb[0] = (size_t)w * (f->alpha ? 4u : 3u);
        else if (f->sampling == 1) rb[0] = (size_t)(w / 2) * 4u;
        else rb[0] = (size_t)(w / 2) * 6u;
        rows[0] = f->sampling == 2 ? (size_t)(h / 2) : (size_t)h;
        n = 1;
    }
    *np = n;
    return 0;
}

static void t_free(timg *im)
{
    int i;
    for (i = 0; i < 5; ++i) free(im->d.planes[i].data);
    memset(im, 0, sizeof *im);
}

/* 按 format 分配紧排或带 padding 的平面；fill 为 -1 随机，否则用该字节填充。 */
static int t_alloc(timg *im, uint32_t format, int w, int h, int pad, int fill)
{
    int i;
    memset(im, 0, sizeof *im);
    if (!tf_parse(format, &im->f)) return 0;
    t_shape(&im->f, w, h, &im->np, im->rb, im->rows);
    im->pad = pad;
    im->d.width = (uint32_t)w;
    im->d.height = (uint32_t)h;
    im->d.format = format;
    for (i = 0; i < im->np; ++i) {
        size_t stride = im->rb[i] + (size_t)pad;
        size_t cap = (im->rows[i] - 1u) * stride + im->rb[i];
        uint8_t *p = (uint8_t *)malloc(cap ? cap : 1u);
        size_t k;
        if (!p) return 0;
        if (fill >= 0) memset(p, fill, cap);
        else for (k = 0; k < cap; ++k) p[k] = rng_u8();
        im->d.planes[i].data = p;
        im->d.planes[i].stride = stride;
        im->d.planes[i].capacity = cap;
    }
    return 1;
}

static uint8_t *t_at(const timg *im, int ch, int x, int y)
{
    const tf *f = &im->f;
    if (f->model == 0) {
        if (f->layout == 0) {
            int i, bpp = f->channels;
            uint8_t *src = im->d.planes[0].data;
            for (i = 0; i < f->channels; ++i)
                if (f->perm[i] == ch)
                    return src + (size_t)y * im->d.planes[0].stride + (size_t)x * (size_t)bpp + i;
            return NULL;
        }
        {
            int i;
            for (i = 0; i < f->channels; ++i)
                if (f->perm[i] == ch)
                    return im->d.planes[i].data + (size_t)y * im->d.planes[i].stride + (size_t)x;
            return NULL;
        }
    }
    switch (ch) {
    case 0:
        if (f->layout == 0) {
            if (f->sampling == 0) {
                uint8_t *src = im->d.planes[0].data;
                int bpp = f->alpha ? 4 : 3;
                return src + (size_t)y * im->d.planes[0].stride + (size_t)x * (size_t)bpp
                       + (f->alpha ? 1 : 0);
            }
            if (f->sampling == 1) {
                static const int yy[4][2] = {{0, 2}, {1, 3}, {0, 2}, {1, 3}};
                return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride
                       + (size_t)(x >> 1) * 4u + (size_t)yy[f->order][x & 1];
            }
            return im->d.planes[0].data + (size_t)(y >> 1) * im->d.planes[0].stride
                   + (size_t)(x >> 1) * 6u + (size_t)((y & 1) * 2 + (x & 1));
        }
        return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride + (size_t)x;
    case 1:
    case 2: {
        int isv = (ch == 2);
        if (f->layout == 1) {
            int pos = f->order == 0 ? (isv ? 1 : 0) : (isv ? 0 : 1);
            return im->d.planes[1].data + (size_t)y * im->d.planes[1].stride
                   + (size_t)x * 2u + (size_t)pos;
        }
        if (f->layout == 2) {
            int pi = f->order == 0 ? (isv ? 2 : 1) : (isv ? 1 : 2);
            return im->d.planes[pi].data + (size_t)y * im->d.planes[pi].stride + (size_t)x;
        }
        if (f->sampling == 0) {
            int pos = 1 + (f->order == 0 ? (isv ? 1 : 0) : (isv ? 0 : 1));
            if (f->alpha) pos += 1;
            return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride
                   + (size_t)x * (f->alpha ? 4u : 3u) + (size_t)pos;
        }
        if (f->sampling == 1) {
            static const int uvp[4][2] = {{1, 3}, {0, 2}, {3, 1}, {2, 0}};
            return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride
                   + (size_t)x * 4u + (size_t)uvp[f->order][isv ? 1 : 0];
        }
        return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride
               + (size_t)x * 6u + (size_t)(f->order == 0 ? (isv ? 5 : 4) : (isv ? 4 : 5));
    }
    default:
        if (f->layout == 0) {
            if (f->sampling == 0 && f->alpha)
                return im->d.planes[0].data + (size_t)y * im->d.planes[0].stride
                       + (size_t)x * 4u;
            return NULL;
        }
        if (f->layout == 1) {
            if (f->alpha)
                return im->d.planes[2].data + (size_t)y * im->d.planes[2].stride + (size_t)x;
            return NULL;
        }
        if (f->alpha)
            return im->d.planes[3].data + (size_t)y * im->d.planes[3].stride + (size_t)x;
        return NULL;
    }
}

static uint8_t t_get(const timg *im, int ch, int x, int y)
{
    uint8_t *p = t_at(im, ch, x, y);
    return p ? *p : 0u;
}

static void t_put(timg *im, int ch, int x, int y, uint8_t v)
{
    uint8_t *p = t_at(im, ch, x, y);
    if (p) *p = v;
}

/* 检查 padding 字节仍为哨兵 0xA5（decode 不得越界写或写 padding）。 */
static int t_padding_intact(const timg *im)
{
    int i;
    size_t r, k;
    for (i = 0; i < im->np; ++i) {
        if (im->rows[i] <= 1) continue;
        for (r = 0; r + 1 < im->rows[i]; ++r) {
            const uint8_t *row = im->d.planes[i].data + r * im->d.planes[i].stride;
            for (k = im->rb[i]; k < im->d.planes[i].stride; ++k)
                if (row[k] != 0xA5u) return 0;
        }
    }
    return 1;
}

typedef struct limg {
    int model, sampling, alpha, w, h, cw, ch;
    uint8_t *p[4];
} limg;

static int l_alloc(limg *l, int model, int sampling, int alpha, int w, int h)
{
    int i, nch;
    memset(l, 0, sizeof *l);
    l->model = model; l->sampling = sampling; l->alpha = alpha;
    l->w = w; l->h = h;
    l->cw = t_cw(w, sampling);
    l->ch = t_ch(h, sampling);
    nch = 3 + alpha;
    for (i = 0; i < nch; ++i) {
        size_t n;
        if (model == 0) n = (size_t)w * (size_t)h;
        else if (i == 1 || i == 2) n = (size_t)l->cw * (size_t)l->ch;
        else n = (size_t)w * (size_t)h;
        l->p[i] = (uint8_t *)malloc(n);
        if (!l->p[i]) return 0;
    }
    return 1;
}

static void l_free(limg *l)
{
    int i;
    for (i = 0; i < 4; ++i) free(l->p[i]);
    memset(l, 0, sizeof *l);
}

static uint32_t l_plane_n(const limg *l, int ch)
{
    if (l->model == 1 && (ch == 1 || ch == 2)) return (uint32_t)l->cw * (uint32_t)l->ch;
    return (uint32_t)l->w * (uint32_t)l->h;
}

static void l_fill_random(limg *l)
{
    int ch;
    uint32_t i;
    for (ch = 0; ch < 3 + l->alpha; ++ch) {
        uint32_t n = l_plane_n(l, ch);
        for (i = 0; i < n; ++i) l->p[ch][i] = rng_u8();
    }
}

/* kind 0 随机；1 水平周期（组级重复）；2 稀疏 RUN/变化；3 渐变+噪声。 */
static void l_fill_kind(limg *l, int kind)
{
    int ch;
    uint32_t x, y;
    if (kind == 0) { l_fill_random(l); return; }
    for (ch = 0; ch < 3 + l->alpha; ++ch) {
        int cw = (l->model == 1 && (ch == 1 || ch == 2)) ? l->cw : l->w;
        int chh = (l->model == 1 && (ch == 1 || ch == 2)) ? l->ch : l->h;
        int is_chroma = (l->model == 1 && (ch == 1 || ch == 2));
        int period = is_chroma ? 16 : (l->sampling == 0 ? 16 : 32);
        uint32_t seed = (uint32_t)(ch * 7919 + 13);
        for (y = 0; y < (uint32_t)chh; ++y) {
            for (x = 0; x < (uint32_t)cw; ++x) {
                uint8_t v = 0;
                if (kind == 1) {
                    uint32_t k = x % (uint32_t)period;
                    v = (uint8_t)((k * 37u + y * 11u + seed) * 13u + (k >> 1));
                } else if (kind == 2) {
                    uint32_t k = x % (uint32_t)period;
                    if (y % 3u == 1u) v = (uint8_t)(seed + y);
                    else if (k == 0u || (k >= 16u && k < 18u)) v = (uint8_t)(seed + 7u);
                    else v = (uint8_t)((seed * 3u + k * 5u + y));
                } else if (kind == 3) {
                    int noise = (int)(rng_u32() % 11u) - 5;
                    v = (uint8_t)(((int)(x * 3u + y * 2u + seed) + noise) & 255);
                }
                if (l->model == 1 && (ch == 1 || ch == 2))
                    l->p[ch][y * (uint32_t)cw + x] = v;
                else
                    l->p[ch][y * (uint32_t)cw + x] = v;
            }
        }
    }
}

static void l_write(const limg *l, timg *im)
{
    int ch, x, y;
    for (ch = 0; ch < 3 + l->alpha; ++ch) {
        int cw = (l->model == 1 && (ch == 1 || ch == 2)) ? l->cw : l->w;
        int chh = (l->model == 1 && (ch == 1 || ch == 2)) ? l->ch : l->h;
        for (y = 0; y < chh; ++y)
            for (x = 0; x < cw; ++x)
                t_put(im, ch, x, y, l->p[ch][y * (uint32_t)cw + x]);
    }
}

static int l_check(const limg *l, const timg *im, const char *tag)
{
    int ch, x, y;
    if (im->f.model != l->model || im->f.sampling != l->sampling || im->f.alpha != l->alpha) {
        fprintf(stderr, "FAIL %s: logical-vs-layout model mismatch\n", tag);
        return 0;
    }
    for (ch = 0; ch < 3 + l->alpha; ++ch) {
        int cw = (l->model == 1 && (ch == 1 || ch == 2)) ? l->cw : l->w;
        int chh = (l->model == 1 && (ch == 1 || ch == 2)) ? l->ch : l->h;
        for (y = 0; y < chh; ++y)
            for (x = 0; x < cw; ++x) {
                uint8_t want = l->p[ch][y * (uint32_t)cw + x];
                uint8_t got = t_get(im, ch, x, y);
                if (want != got) {
                    fprintf(stderr, "FAIL %s: ch=%d x=%d y=%d want=%u got=%u fmt=0x%02X\n",
                            tag, ch, x, y, (unsigned)want, (unsigned)got,
                            (unsigned)im->d.format);
                    return 0;
                }
            }
    }
    return 1;
}

static int t_prepare(timg *im, const limg *l, uint32_t format, int pad)
{
    if (!t_alloc(im, format, l->w, l->h, pad, -1)) return 0;
    if (im->f.model != l->model || im->f.sampling != l->sampling || im->f.alpha != l->alpha)
        return 0;
    l_write(l, im);
    return 1;
}

static void set_default_opts(qn_options *o)
{
    qn_options_default(o);
}

/* 编码；返回 qn_encode 的错误码（0 成功）。buf 由调用方 free。 */
static int encode_buf(timg *im, const qn_options *opt, uint8_t **buf, size_t *len)
{
    size_t bound;
    uint8_t *b;
    int e;
    im->d.options = *opt;
    bound = qn_encode_bound(&im->d);
    if (bound == 0) return -1000;
    b = (uint8_t *)malloc(bound);
    if (!b) return -1001;
    e = qn_encode(&im->d, b, bound, len);
    if (e != QN_OK) { free(b); return e; }
    CHECK(*len <= bound, "encoded %lu > bound %lu", (unsigned long)*len, (unsigned long)bound);
    *buf = b;
    return 0;
}

/* 解码到 format；检查 width/height 回填、逐样本内容与 padding 哨兵。 */
static int decode_check(const uint8_t *buf, size_t len, uint32_t format, const limg *l,
                        int pad, int swar, const char *tag, timg *out_keep)
{
    timg out;
    int e;
    int ok;
    if (!t_alloc(&out, format, l->w, l->h, pad, pad ? 0xA5 : -1)) return -1001;
    out.d.width = 0u;
    out.d.height = 0u;
    out.d.options.swar = (uint8_t)(swar ? 1 : 0);
    e = qn_decode(buf, len, &out.d, NULL);
    if (e != QN_OK) {
        fprintf(stderr, "FAIL %s: qn_decode=%d (%s) fmt=0x%02X\n", tag, e, qn_error_str(e),
                (unsigned)format);
        t_free(&out);
        return e;
    }
    CHECK(out.d.width == (uint32_t)l->w && out.d.height == (uint32_t)l->h,
          "%s: width/height fillback", tag);
    ok = l_check(l, &out, tag);
    CHECK(ok, "%s: logical compare fmt=0x%02X swar=%d", tag, (unsigned)format, swar);
    if (pad) CHECK(t_padding_intact(&out), "%s: padding was written", tag);
    if (out_keep) *out_keep = out; else t_free(&out);
    return QN_OK;
}

static uint32_t t_rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void t_wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 255u);
    p[1] = (uint8_t)((v >> 8) & 255u);
    p[2] = (uint8_t)((v >> 16) & 255u);
    p[3] = (uint8_t)((v >> 24) & 255u);
}

static int test_format_table(void)
{
    int f, n = 0;
    for (f = 0; f <= 255; ++f) {
        tf t;
        int want = tf_parse((uint32_t)f, &t);
        int got = qn_format_check((uint32_t)f) == QN_OK ? 1 : 0;
        CHECK(want == got, "format 0x%02X validity want=%d got=%d", f, want, got);
        n += got;
    }
    CHECK(n == 94, "valid format count is %d, expected 94", n);
    CHECK(qn_format_check(0x100u) != QN_OK, "format >255 rejected");
    CHECK(qn_format_check(0x8Cu) != QN_OK, "packed 4:2:2 alpha reserved");
    CHECK(qn_format_check(0x8Du) != QN_OK, "packed 4:2:2 alpha reserved");
    CHECK(qn_format_check(0x94u) != QN_OK, "packed 4:2:0 alpha reserved");
    CHECK(qn_format_check(0x95u) != QN_OK, "packed 4:2:0 alpha reserved");
    printf("format table: %d valid formats\n", n);
    return 0;
}

static int test_header_baseline(void)
{
    limg l;
    timg im;
    qn_options o;
    uint8_t *buf = NULL;
    size_t n = 0;
    int e;
    qn_info info;
    if (!l_alloc(&l, 0, 0, 0, 20, 3)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x03, 2)) return 1;
    set_default_opts(&o);
    CHECK(o.dict == QN_DICT_DIRECT && o.diff2 == 1u, "default options baseline");
    e = encode_buf(&im, &o, &buf, &n);
    REQUIRE(e == 0, "header baseline encode %d", e);
    CHECK(n > 32u, "stream has payload");
    CHECK(memcmp(buf, "QNXT", 4) == 0, "magic");
    CHECK(buf[4] == 1u, "version 1");
    CHECK(buf[5] == 0u && buf[6] == 0u && buf[7] == 0u, "model/sampling/alpha");
    CHECK(t_rd32(buf + 8) == 20u && t_rd32(buf + 12) == 3u, "width/height LE");
    CHECK(t_rd32(buf + 16) == 0x5u, "flags default dict=1 diff2=1 -> 0x%X", t_rd32(buf + 16));
    CHECK(buf[20] == 0u && buf[21] == 0u && buf[22] == 0u && buf[23] == 0u, "slice_rows+reserved");
    CHECK(t_rd32(buf + 24) > 0u, "total_tags");
    CHECK(t_rd32(buf + 28) == 0u, "reserved2");
    e = qn_decode_info(buf, n, &info);
    CHECK(e == QN_OK, "decode_info %d", e);
    CHECK(info.width == 20u && info.height == 3u && info.model == 0u && info.sampling == 0u &&
          info.alpha == 0u, "info geometry");
    CHECK(info.options.dict == QN_DICT_DIRECT && info.options.diff2 == 1u &&
          info.options.raw_skip == 0u && info.options.swar == 0u &&
          info.options.tag_group == 0u && info.options.long_match == 0u &&
          info.options.slice_rows == 0u && info.options.rgb_transform == 0u &&
          info.options.pred420 == 0u, "info options");
    free(buf);
    t_free(&im);
    l_free(&l);
    /* 检查 flags 位布局与 slice_rows：一个全开的组合（RGB 模型）。 */
    if (!l_alloc(&l, 0, 0, 1, 33, 17)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x04, 0)) return 1;
    memset(&o, 0, sizeof o);
    o.dict = QN_DICT_FIFO;
    o.diff2 = 0u;
    o.rgb_transform = 1u;
    o.long_match = 1u;
    o.tag_group = 16u;
    o.slice_rows = 8u;
    o.raw_skip = 3u;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0, "flags combo encode %d", e);
    if (e == 0) {
        uint32_t flags = t_rd32(buf + 16);
        CHECK(flags == (2u | (0u << 2) | (1u << 3) | (1u << 7) | (1u << 8)),
              "flags combo bits 0x%X", flags);
        CHECK(buf[20] == 8u, "slice_rows byte");
        e = qn_decode_info(buf, n, &info);
        CHECK(e == QN_OK, "combo info %d", e);
        CHECK(info.options.dict == QN_DICT_FIFO && info.options.diff2 == 0u &&
              info.options.rgb_transform == 1u && info.options.long_match == 1u &&
              info.options.tag_group == 16u && info.options.slice_rows == 8u &&
              info.options.raw_skip == 0u && info.options.swar == 0u,
              "combo info options roundtrip");
        CHECK(decode_check(buf, n, 0x04, &l, 0, 0, "flags combo", NULL) == QN_OK,
              "flags combo decode");
        free(buf);
    }
    t_free(&im);
    l_free(&l);
    return 0;
}

static int test_basic_roundtrips(void)
{
    int f, count = 0;
    for (f = 0; f <= 255; ++f) {
        tf ft;
        limg l;
        timg im;
        qn_options o;
        uint8_t *buf = NULL;
        size_t n = 0;
        int e;
        int w, h;
        if (!tf_parse((uint32_t)f, &ft)) continue;
        w = (ft.layout == 0 && ft.sampling != 0) ? 18 : 19;
        h = (ft.layout == 0 && ft.sampling == 2) ? 12 : 13;
        if (!l_alloc(&l, ft.model, ft.sampling, ft.alpha, w, h)) return 1;
        l_fill_random(&l);
        CHECK(t_prepare(&im, &l, (uint32_t)f, 3), "prepare fmt 0x%02X", f);
        set_default_opts(&o);
        e = encode_buf(&im, &o, &buf, &n);
        CHECK(e == 0, "basic encode fmt=0x%02X err=%d", f, e);
        if (e == 0) {
            char tag[64];
            sprintf(tag, "basic fmt=0x%02X", f);
            CHECK(decode_check(buf, n, (uint32_t)f, &l, 2, 0, tag, NULL) == QN_OK,
                  "basic decode scalar fmt=0x%02X", f);
            CHECK(decode_check(buf, n, (uint32_t)f, &l, 1, 1, tag, NULL) == QN_OK,
                  "basic decode swar fmt=0x%02X", f);
            CHECK(qn_decode_info(buf, n, &(qn_info){0}) == QN_OK, "info fmt=0x%02X", f);
            free(buf);
        }
        t_free(&im);
        l_free(&l);
        count++;
    }
    printf("basic roundtrips: %d formats\n", count);
    return 0;
}

static qn_options group_variant(int model, int sampling)
{
    qn_options o;
    qn_options_default(&o);
    o.slice_rows = 8u;
    o.long_match = 1u;
    if (model == 0) {
        o.rgb_transform = 1u;
        o.dict = QN_DICT_FIFO;
        o.tag_group = 16u;
    } else if (sampling == 2) {
        o.pred420 = QN_PRED_PAETH;
        o.raw_skip = 2u;
        o.tag_group = 32u;
    } else if (sampling == 1) {
        o.dict = QN_DICT_FIFO;
        o.diff2 = 0u;
        o.tag_group = 16u;
    } else {
        o.dict = QN_DICT_NONE;
        o.tag_group = 32u;
    }
    return o;
}

static int test_layout_matrix(void)
{
    int model, sampling, alpha, variant;
    for (model = 0; model <= 1; ++model) {
        for (sampling = 0; sampling <= 2; ++sampling) {
            if (model == 0 && sampling != 0) continue;
            for (alpha = 0; alpha <= 1; ++alpha) {
                for (variant = 0; variant <= 1; ++variant) {
                    limg l;
                    timg im;
                    qn_options o;
                    uint8_t *ref = NULL;
                    size_t refn = 0;
                    int f, found = 0, e;
                    int w = sampling == 0 ? 37 : 36;
                    int h = sampling == 0 ? 19 : 18;
                    char tag[96];
                    if (!l_alloc(&l, model, sampling, alpha, w, h)) return 1;
                    l_fill_kind(&l, variant == 0 ? 0 : 1);
                    if (variant == 0) set_default_opts(&o);
                    else o = group_variant(model, sampling);
                    for (f = 0; f <= 255; ++f) {
                        tf ft;
                        if (!tf_parse((uint32_t)f, &ft)) continue;
                        if (ft.model != model || ft.sampling != sampling || ft.alpha != alpha) continue;
                        if (!t_prepare(&im, &l, (uint32_t)f, (f + variant) % 5)) return 1;
                        if (!found) {
                            e = encode_buf(&im, &o, &ref, &refn);
                            CHECK(e == 0, "layout ref encode m%d s%d a%d fmt=0x%02X e=%d",
                                  model, sampling, alpha, f, e);
                            found = 1;
                        } else {
                            uint8_t *b = NULL;
                            size_t bn = 0;
                            e = encode_buf(&im, &o, &b, &bn);
                            CHECK(e == 0, "layout encode m%d s%d a%d fmt=0x%02X e=%d",
                                  model, sampling, alpha, f, e);
                            if (e == 0) {
                                CHECK(bn == refn && memcmp(b, ref, bn) == 0,
                                      "stream differs across layouts m%d s%d a%d v%d fmt=0x%02X",
                                      model, sampling, alpha, variant, f);
                                free(b);
                            }
                        }
                        sprintf(tag, "layout m%d s%d a%d v%d fmt=0x%02X", model, sampling, alpha, variant, f);
                        e = decode_check(ref, refn, (uint32_t)f, &l, (f % 3) ? 3 : 0,
                                         (f + variant) & 1, tag, NULL);
                        CHECK(e == QN_OK, "layout decode %s", tag);
                        t_free(&im);
                    }
                    CHECK(found, "layout group found formats m%d s%d a%d", model, sampling, alpha);
                    free(ref);
                    l_free(&l);
                }
            }
        }
    }
    printf("layout matrix: 8 groups x 2 option sets, all formats compared\n");
    return 0;
}

static int variant_setup(int which, qn_options *o)
{
    qn_options_default(o);
    switch (which) {
    case 0: break;
    case 1: o->dict = QN_DICT_NONE; break;
    case 2: o->dict = QN_DICT_FIFO; break;
    case 3: o->diff2 = 0u; break;
    case 4: o->rgb_transform = 1u; break;
    case 5: o->pred420 = QN_PRED_UP; break;
    case 6: o->pred420 = QN_PRED_UP_LEFT; break;
    case 7: o->pred420 = QN_PRED_GRADIENT; break;
    case 8: o->pred420 = QN_PRED_AVERAGE; break;
    case 9: o->pred420 = QN_PRED_PAETH; break;
    case 10: o->raw_skip = 1u; break;
    case 11: o->raw_skip = 2u; break;
    case 12: o->raw_skip = 4u; break;
    case 13: o->long_match = 1u; break;
    case 14: o->tag_group = 16u; break;
    case 15: o->tag_group = 32u; break;
    case 16: o->slice_rows = 8u; break;
    case 17:
        o->dict = QN_DICT_FIFO;
        o->long_match = 1u;
        o->tag_group = 16u;
        o->slice_rows = 8u;
        break;
    case 18:
        o->raw_skip = 1u;
        o->tag_group = 32u;
        o->slice_rows = 16u;
        o->diff2 = 0u;
        break;
    case 19:
        o->rgb_transform = 1u;
        o->raw_skip = 2u;
        o->long_match = 1u;
        o->tag_group = 16u;
        o->slice_rows = 8u;
        break;
    case 20:
        o->pred420 = QN_PRED_PAETH;
        o->dict = QN_DICT_FIFO;
        o->raw_skip = 1u;
        o->long_match = 1u;
        o->tag_group = 32u;
        o->slice_rows = 16u;
        o->diff2 = 0u;
        break;
    case 21:
        o->dict = QN_DICT_NONE;
        o->tag_group = 32u;
        o->slice_rows = 8u;
        o->pred420 = QN_PRED_GRADIENT;
        break;
    case 22:
        o->rgb_transform = 1u;
        o->dict = QN_DICT_NONE;
        o->diff2 = 0u;
        o->tag_group = 32u;
        break;
    case 23:
        o->dict = QN_DICT_FIFO;
        o->raw_skip = 3u;
        o->slice_rows = 4u;
        break;
    default: return 0;
    }
    return 1;
}

static const uint32_t variant_formats[] = {
    0x03u, 0x04u, 0x02u, 0x44u, 0x05u, 0xC0u, 0xC8u, 0xD0u, 0xD4u, 0xB0u, 0xB1u, 0xA8u,
    0x88u, 0x89u, 0x90u, 0x91u, 0xA0u, 0x84u, 0xC5u, 0xCCu, 0xACu
};

static const int variant_sizes[][2] = {
    {1, 1}, {2, 2}, {15, 1}, {16, 16}, {17, 5}, {31, 3}, {32, 2}, {33, 7}, {35, 9},
    {48, 4}, {64, 34}, {96, 10}
};

static int test_variants(void)
{
    int vi, fi, si;
    int cases = 0;
    for (vi = 0; vi < 24; ++vi) {
        qn_options o;
        if (!variant_setup(vi, &o)) continue;
        for (fi = 0; fi < (int)(sizeof variant_formats / sizeof variant_formats[0]); ++fi) {
            uint32_t fmt = variant_formats[fi];
            tf ft;
            if (!tf_parse(fmt, &ft)) continue;
            if (o.rgb_transform && ft.model != 0) continue;
            if (o.pred420 != 0 && !(ft.model == 1 && ft.sampling == 2)) continue;
            for (si = 0; si < (int)(sizeof variant_sizes / sizeof variant_sizes[0]); ++si) {
                int w = variant_sizes[si][0], h = variant_sizes[si][1];
                limg l;
                timg im;
                uint8_t *buf = NULL;
                size_t n = 0;
                int e;
                char tag[128];
                if (ft.layout == 0 && ft.sampling == 1 && (w & 1)) continue;
                if (ft.layout == 0 && ft.sampling == 2 && ((w & 1) || (h & 1))) continue;
                if (!l_alloc(&l, ft.model, ft.sampling, ft.alpha, w, h)) return 1;
                l_fill_kind(&l, (vi + si + fi) % 4);
                if (!t_prepare(&im, &l, fmt, (vi + si) % 4)) return 1;
                sprintf(tag, "variant %d fmt=0x%02X %dx%d", vi, fmt, w, h);
                e = encode_buf(&im, &o, &buf, &n);
                CHECK(e == 0, "%s encode err=%d", tag, e);
                if (e == 0) {
                    e = decode_check(buf, n, fmt, &l, (si % 3) * 2, 0, tag, NULL);
                    CHECK(e == QN_OK, "%s scalar decode", tag);
                    e = decode_check(buf, n, fmt, &l, si % 2, 1, tag, NULL);
                    CHECK(e == QN_OK, "%s swar decode", tag);
                    free(buf);
                }
                t_free(&im);
                l_free(&l);
                cases++;
            }
        }
    }
    printf("variants: %d roundtrip cases (24 option sets)\n", cases);
    return 0;
}

static uint32_t test_hash_slot(const uint8_t *b)
{
    uint64_t h = 1469598103934665603ULL;
    int i;
    for (i = 0; i < 16; ++i) { h ^= b[i]; h *= 1099511628211ULL; }
    h ^= h >> 32;
    return (uint32_t)(h & 63u);
}

static int decode_only(const uint8_t *buf, size_t n, uint32_t format, int w, int h,
                       int pad, int swar, timg *out)
{
    int e;
    if (!t_alloc(out, format, w, h, pad, -1)) return -1001;
    out->d.width = 0u;
    out->d.height = 0u;
    out->d.options.swar = (uint8_t)(swar ? 1 : 0);
    e = qn_decode(buf, n, &out->d, NULL);
    return e;
}

static int t_valid_equal(const timg *a, const timg *b)
{
    int i;
    size_t r;
    if (a->np != b->np) return 0;
    for (i = 0; i < a->np; ++i) {
        if (a->rb[i] != b->rb[i] || a->rows[i] != b->rows[i]) return 0;
        for (r = 0; r < a->rows[i]; ++r) {
            const uint8_t *pa = a->d.planes[i].data + r * a->d.planes[i].stride;
            const uint8_t *pb = b->d.planes[i].data + r * b->d.planes[i].stride;
            if (memcmp(pa, pb, a->rb[i]) != 0) return 0;
        }
    }
    return 1;
}

static int t_plane_is_chroma(const tf *f, int pi)
{
    if (f->model == 0) return 0;
    if (f->layout == 2) return pi == 1 || pi == 2;
    if (f->layout == 1) return pi == 1;
    return 0;
}

static void t_slice_row_range(const tf *f, int pi, int start, int end, int *r0, int *r1)
{
    int chroma = t_plane_is_chroma(f, pi);
    if (f->model == 1 && f->sampling == 2 && (chroma || f->layout == 0)) {
        *r0 = start / 2;
        *r1 = (end + 1) / 2;
    } else {
        *r0 = start;
        *r1 = end;
    }
}

static int test_semantics(void)
{
    limg l;
    timg im;
    qn_options o;
    uint8_t *buf = NULL;
    size_t n = 0;
    int e;
    int i;

    /* ---- 短尾与 RUN / DIFF2 的最小编码尺寸 ---- */
    if (!l_alloc(&l, 0, 0, 0, 5, 1)) return 1;
    memset(l.p[0], 0, 5); memset(l.p[1], 0, 5); memset(l.p[2], 0, 5);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    qn_options_default(&o);
    o.dict = QN_DICT_NONE;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0 && n == 47u, "tail inline size expected 47 got %lu e=%d", (unsigned long)n, e);
    free(buf); buf = NULL;
    o.tag_group = 16u;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0 && n == 51u, "tail taggroup size expected 51 got %lu e=%d", (unsigned long)n, e);
    if (e == 0) CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "tail taggroup", NULL) == QN_OK, "tail taggroup decode");
    free(buf); buf = NULL;
    t_free(&im); l_free(&l);

    if (!l_alloc(&l, 0, 0, 0, 16, 1)) return 1;
    memset(l.p[0], 0, 16); memset(l.p[1], 0, 16); memset(l.p[2], 0, 16);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    qn_options_default(&o);
    o.dict = QN_DICT_NONE;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0 && n == 35u, "zero image RUN size expected 35 got %lu e=%d", (unsigned long)n, e);
    if (e == 0) CHECK(decode_check(buf, n, 0x03, &l, 0, 1, "run zero", NULL) == QN_OK, "run zero decode");
    free(buf); buf = NULL;
    for (i = 0; i < 16; ++i) { l.p[0][i] = 1; l.p[1][i] = 1; l.p[2][i] = 1; }
    t_free(&im);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0 && n == 47u, "ones DIFF2 size expected 47 got %lu e=%d", (unsigned long)n, e);
    if (e == 0) CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "ones", NULL) == QN_OK, "ones decode");
    free(buf); buf = NULL;
    t_free(&im); l_free(&l);

    /* ---- 字典：周期块使 INDEX 命中；直接映射碰撞覆盖；FIFO 扫描 ---- */
    if (!l_alloc(&l, 0, 0, 0, 96, 2)) return 1;
    l_fill_kind(&l, 1);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    {
        size_t s_none, s_direct, s_fifo;
        qn_options od, of;
        uint8_t *bn = NULL;
        size_t nn = 0;
        qn_options_default(&o);
        o.dict = QN_DICT_NONE;
        e = encode_buf(&im, &o, &bn, &nn);
        CHECK(e == 0, "dict none encode %d", e);
        s_none = nn;
        CHECK(decode_check(bn, nn, 0x03, &l, 0, 0, "dict none", NULL) == QN_OK, "dict none decode");
        free(bn);
        qn_options_default(&od);
        e = encode_buf(&im, &od, &buf, &n);
        CHECK(e == 0, "dict direct encode %d", e);
        s_direct = n;
        CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "dict direct", NULL) == QN_OK, "dict direct decode");
        free(buf); buf = NULL;
        qn_options_default(&of);
        of.dict = QN_DICT_FIFO;
        e = encode_buf(&im, &of, &buf, &n);
        CHECK(e == 0, "dict fifo encode %d", e);
        s_fifo = n;
        CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "dict fifo", NULL) == QN_OK, "dict fifo decode");
        free(buf); buf = NULL;
        CHECK(s_direct < s_none, "dict direct %lu should beat none %lu",
              (unsigned long)s_direct, (unsigned long)s_none);
        CHECK(s_fifo < s_none, "dict fifo %lu should beat none %lu",
              (unsigned long)s_fifo, (unsigned long)s_none);
        printf("dict: none=%lu direct=%lu fifo=%lu bytes (96x2 periodic)\n",
               (unsigned long)s_none, (unsigned long)s_direct, (unsigned long)s_fifo);
    }
    t_free(&im); l_free(&l);

    /* 哈希碰撞：两个不同块映射同槽，直接映射后写入覆盖前块；再次出现仍须正确还原。 */
    {
        uint8_t A[16], B[16], C[16];
        uint32_t slot;
        int tries = 0;
        for (i = 0; i < 16; ++i) A[i] = rng_u8();
        slot = test_hash_slot(A);
        do {
            for (i = 0; i < 16; ++i) B[i] = rng_u8();
            tries++;
        } while ((test_hash_slot(B) != slot || memcmp(A, B, 16) == 0) && tries < 100000);
        CHECK(test_hash_slot(B) == slot && memcmp(A, B, 16) != 0, "collision pair found in %d tries", tries);
        for (i = 0; i < 16; ++i) C[i] = rng_u8();
        if (!l_alloc(&l, 0, 0, 0, 32, 1)) return 1;
        for (i = 0; i < 16; ++i) {
            l.p[0][i] = A[i]; l.p[1][i] = B[i]; l.p[2][i] = C[i];
            l.p[0][16 + i] = A[i]; l.p[1][16 + i] = B[i]; l.p[2][16 + i] = C[i];
        }
        if (!t_prepare(&im, &l, 0x03, 0)) return 1;
        qn_options_default(&o);
        e = encode_buf(&im, &o, &buf, &n);
        CHECK(e == 0, "collision encode %d", e);
        if (e == 0) {
            CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "collision direct", NULL) == QN_OK,
                  "collision direct decode");
            free(buf); buf = NULL;
        }
        o.dict = QN_DICT_FIFO;
        e = encode_buf(&im, &o, &buf, &n);
        CHECK(e == 0, "collision fifo encode %d", e);
        if (e == 0) {
            CHECK(decode_check(buf, n, 0x03, &l, 0, 0, "collision fifo", NULL) == QN_OK,
                  "collision fifo decode");
            free(buf); buf = NULL;
        }
        t_free(&im); l_free(&l);
    }

    /* ---- 组级长匹配：水平重复组触发 LM；单组/最后组不触发 ---- */
    if (!l_alloc(&l, 0, 0, 0, 96, 1)) return 1;
    l_fill_kind(&l, 1);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    {
        uint8_t *b0 = NULL, *b1 = NULL;
        size_t n0 = 0, n1 = 0;
        qn_options_default(&o);
        o.dict = QN_DICT_NONE;
        e = encode_buf(&im, &o, &b0, &n0);
        CHECK(e == 0, "lm base encode %d", e);
        o.long_match = 1u;
        e = encode_buf(&im, &o, &b1, &n1);
        CHECK(e == 0, "lm encode %d", e);
        CHECK(n1 < n0, "long_match should shrink periodic RGB 96x1: %lu -> %lu",
              (unsigned long)n0, (unsigned long)n1);
        CHECK(decode_check(b1, n1, 0x03, &l, 0, 1, "lm rgb", NULL) == QN_OK, "lm decode");
        free(b0); free(b1);
        t_free(&im); l_free(&l);
        if (!l_alloc(&l, 0, 0, 0, 32, 1)) return 1;
        l_fill_kind(&l, 1);
        if (!t_prepare(&im, &l, 0x03, 0)) return 1;
        qn_options_default(&o);
        o.dict = QN_DICT_NONE;
        e = encode_buf(&im, &o, &b0, &n0);
        qn_options_default(&o);
        o.dict = QN_DICT_NONE;
        o.long_match = 1u;
        e = encode_buf(&im, &o, &b1, &n1);
        CHECK(e == 0 && n0 == n1 && memcmp(b0 + 32, b1 + 32, n0 - 32) == 0,
              "long_match must not alter single-group row (%lu vs %lu)",
              (unsigned long)n0, (unsigned long)n1);
        free(b0); free(b1);
        t_free(&im); l_free(&l);
    }
    if (!l_alloc(&l, 1, 2, 1, 128, 18)) return 1;
    l_fill_kind(&l, 1);
    if (!t_prepare(&im, &l, 0xD4, 0)) return 1;
    {
        qn_options o2;
        qn_options_default(&o2);
        o2.dict = QN_DICT_FIFO;
        o2.long_match = 1u;
        o2.tag_group = 32u;
        o2.slice_rows = 8u;
        e = encode_buf(&im, &o2, &buf, &n);
        CHECK(e == 0, "lm combo encode %d", e);
        if (e == 0) {
            CHECK(decode_check(buf, n, 0xD4, &l, 0, 1, "lm combo 420", NULL) == QN_OK,
                  "lm combo 420 decode");
            free(buf); buf = NULL;
        }
        t_free(&im); l_free(&l);
    }

    /* ---- RAW 跳步：噪声后接常量区，跳步造成更大码流但必须可解码 ---- */
    if (!l_alloc(&l, 0, 0, 0, 640, 1)) return 1;
    {
        uint32_t x;
        for (x = 0; x < 640; ++x) {
            uint8_t v = x < 320 ? rng_u8() : 5u;
            l.p[0][x] = v;
            l.p[1][x] = x < 320 ? rng_u8() : 5u;
            l.p[2][x] = x < 320 ? rng_u8() : 5u;
        }
    }
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    {
        uint8_t *b0 = NULL, *b1 = NULL;
        size_t n0 = 0, n1 = 0;
        qn_options_default(&o);
        o.dict = QN_DICT_NONE;
        e = encode_buf(&im, &o, &b0, &n0);
        CHECK(e == 0, "rawskip base encode %d", e);
        o.raw_skip = 1u;
        e = encode_buf(&im, &o, &b1, &n1);
        CHECK(e == 0, "rawskip encode %d", e);
        CHECK(n1 >= n0, "rawskip size %lu should be >= baseline %lu",
              (unsigned long)n1, (unsigned long)n0);
        CHECK(n1 > n0, "rawskip should actually change stream: %lu vs %lu",
              (unsigned long)n1, (unsigned long)n0);
        CHECK(decode_check(b1, n1, 0x03, &l, 0, 0, "rawskip", NULL) == QN_OK, "rawskip decode");
        free(b0); free(b1);
    }
    t_free(&im); l_free(&l);

    /* ---- alpha 变化必须影响码流；RGB 变换必须改变码流且可逆 ---- */
    if (!l_alloc(&l, 0, 0, 1, 17, 5)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x04, 0)) return 1;
    {
        uint8_t *b0 = NULL, *b1 = NULL;
        size_t n0 = 0, n1 = 0;
        qn_options_default(&o);
        e = encode_buf(&im, &o, &b0, &n0);
        CHECK(e == 0, "alpha base encode %d", e);
        l.p[3][17 * 2 + 3] ^= 0x5Au;
        t_free(&im);
        t_prepare(&im, &l, 0x04, 0);
        e = encode_buf(&im, &o, &b1, &n1);
        CHECK(e == 0, "alpha changed encode %d", e);
        CHECK(n0 != n1 || memcmp(b0, b1, n0 < n1 ? n0 : n1) != 0, "alpha change must change stream");
        CHECK(decode_check(b1, n1, 0x04, &l, 0, 1, "alpha changed", NULL) == QN_OK, "alpha changed decode");
        free(b0); free(b1);
    }
    t_free(&im); l_free(&l);

    if (!l_alloc(&l, 0, 0, 0, 35, 9)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    {
        uint8_t *b0 = NULL, *b1 = NULL;
        size_t n0 = 0, n1 = 0;
        qn_options_default(&o);
        e = encode_buf(&im, &o, &b0, &n0);
        CHECK(e == 0, "transform base encode %d", e);
        o.rgb_transform = 1u;
        e = encode_buf(&im, &o, &b1, &n1);
        CHECK(e == 0, "transform encode %d", e);
        CHECK(n0 != n1 || memcmp(b0, b1, n0 < n1 ? n0 : n1) != 0, "transform must change stream");
        CHECK(decode_check(b1, n1, 0x03, &l, 0, 1, "transform", NULL) == QN_OK, "transform decode");
        CHECK(decode_check(b1, n1, 0x43, &l, 0, 0, "transform planar RGB", NULL) == QN_OK,
              "transform planar decode");
        free(b0); free(b1);
        t_free(&im); l_free(&l);
    }

    /* ---- 4:2:0 下行 Y 的六个固定预测器：可逆且改变码流 ---- */
    {
        int pred;
        uint8_t *left = NULL;
        size_t nleft = 0;
        if (!l_alloc(&l, 1, 2, 0, 64, 32)) return 1;
        l_fill_kind(&l, 3);
        if (!t_prepare(&im, &l, 0xD0, 0)) return 1;
        qn_options_default(&o);
        e = encode_buf(&im, &o, &left, &nleft);
        CHECK(e == 0, "pred left encode %d", e);
        for (pred = 1; pred <= 5; ++pred) {
            uint8_t *b = NULL;
            size_t bn = 0;
            o.pred420 = (uint8_t)pred;
            e = encode_buf(&im, &o, &b, &bn);
            CHECK(e == 0, "pred %d encode %d", pred, e);
            if (e == 0) {
                CHECK(bn != nleft || memcmp(b, left, nleft < bn ? nleft : bn) != 0,
                      "pred420=%d should change stream", pred);
                CHECK(decode_check(b, bn, 0xD0, &l, 0, pred & 1, "pred420", NULL) == QN_OK,
                      "pred420=%d decode", pred);
                CHECK(decode_check(b, bn, 0xD0, &l, 3, (pred + 1) & 1, "pred420 pad", NULL) == QN_OK,
                      "pred420=%d decode padded", pred);
                free(b);
            }
        }
        free(left);
        t_free(&im); l_free(&l);
    }

    /* ---- SWAR 与标量还原逐字节一致 ---- */
    {
        int variant;
        for (variant = 0; variant < 4; ++variant) {
            timg a, b;
            if (!l_alloc(&l, 1, 2, 0, 67, 19)) return 1;
            l_fill_kind(&l, variant);
            if (!t_prepare(&im, &l, 0xD0, 0)) return 1;
            qn_options_default(&o);
            if (variant & 1) o.dict = variant == 1 ? QN_DICT_FIFO : QN_DICT_NONE;
            if (variant >= 2) o.pred420 = QN_PRED_GRADIENT;
            e = encode_buf(&im, &o, &buf, &n);
            CHECK(e == 0, "swar source encode %d", e);
            if (e == 0) {
                int ea = decode_only(buf, n, 0xD0, 67, 19, 3, 0, &a);
                int eb = decode_only(buf, n, 0xD0, 67, 19, 3, 1, &b);
                CHECK(ea == QN_OK && eb == QN_OK, "swar pair decode %d/%d", ea, eb);
                if (ea == QN_OK && eb == QN_OK) {
                    CHECK(t_valid_equal(&a, &b), "swar differs from scalar variant %d", variant);
                    CHECK(l_check(&l, &b, "swar logical"), "swar logical variant %d", variant);
                }
                t_free(&a); t_free(&b);
                free(buf); buf = NULL;
            }
            t_free(&im); l_free(&l);
        }
    }

    /* ---- Slice：目录、整图解码、qn_decode_slice 独立写入各自行 ---- */
    {
        struct { int model, sampling, alpha, w, h; uint32_t fmt; int sr; } scs[] = {
            {0, 0, 0, 65, 19, 0x03u, 8},
            {0, 0, 1, 65, 19, 0x04u, 8},
            {0, 0, 1, 65, 19, 0x44u, 8},
            {1, 2, 0, 67, 19, 0xD0u, 8},
            {1, 2, 0, 64, 32, 0xB0u, 8},
            {1, 2, 1, 64, 32, 0xD4u, 16},
            {1, 1, 0, 65, 19, 0xC8u, 8},
            {1, 0, 0, 65, 19, 0xC0u, 8},
            {1, 2, 0, 64, 32, 0x90u, 8},
            {1, 1, 0, 64, 18, 0x88u, 8},
        };
        int ci;
        for (ci = 0; ci < (int)(sizeof scs / sizeof scs[0]); ++ci) {
            timg full;
            uint32_t sc;
            uint32_t k;
            int ok_all = 1;
            if (!l_alloc(&l, scs[ci].model, scs[ci].sampling, scs[ci].alpha, scs[ci].w, scs[ci].h)) return 1;
            l_fill_kind(&l, 3);
            if (!t_prepare(&im, &l, scs[ci].fmt, 0)) return 1;
            qn_options_default(&o);
            o.slice_rows = (uint8_t)scs[ci].sr;
            e = encode_buf(&im, &o, &buf, &n);
            CHECK(e == 0, "slice encode ci=%d err=%d", ci, e);
            if (e != 0) { t_free(&im); l_free(&l); continue; }
            CHECK(decode_check(buf, n, scs[ci].fmt, &l, 0, 0, "slice full", &full) == QN_OK,
                  "slice full decode ci=%d", ci);
            sc = (uint32_t)((scs[ci].h + scs[ci].sr - 1) / scs[ci].sr);
            CHECK(t_rd32(buf + 32) == sc, "slice directory count %u vs %u", t_rd32(buf + 32), sc);
            CHECK(qn_decode_info(buf, n, &(qn_info){0}) == QN_OK, "slice info");
            for (k = 0; k < sc; ++k) {
                timg part;
                int start = (int)(k * (uint32_t)scs[ci].sr);
                int end = start + scs[ci].sr;
                int p, r, r0, r1;
                int ep;
                if (end > scs[ci].h) end = scs[ci].h;
                if (!t_alloc(&part, scs[ci].fmt, scs[ci].w, scs[ci].h, 0, 0xA5)) return 1;
                part.d.width = 0u;
                part.d.height = 0u;
                part.d.options.swar = (uint8_t)(k & 1u);
                ep = qn_decode_slice(buf, n, k, &part.d);
                CHECK(ep == QN_OK, "decode_slice ci=%d k=%u err=%d", ci, k, ep);
                if (ep != QN_OK) { t_free(&part); ok_all = 0; continue; }
                for (p = 0; p < part.np; ++p) {
                    t_slice_row_range(&part.f, p, start, end, &r0, &r1);
                    for (r = 0; r < (int)part.rows[p]; ++r) {
                        const uint8_t *row = part.d.planes[p].data + (size_t)r * part.d.planes[p].stride;
                        if (r >= r0 && r < r1) {
                            const uint8_t *frow = full.d.planes[p].data + (size_t)r * full.d.planes[p].stride;
                            if (memcmp(row, frow, part.rb[p]) != 0) {
                                fprintf(stderr, "FAIL slice row mismatch ci=%d k=%u p=%d r=%d\n",
                                        ci, k, p, r);
                                ok_all = 0;
                            }
                        } else {
                            size_t j;
                            for (j = 0; j < part.d.planes[p].stride; ++j)
                                if (row[j] != 0xA5u) { ok_all = 0; break; }
                        }
                    }
                }
                t_free(&part);
            }
            CHECK(ok_all, "slice independence ci=%d", ci);
            {
                timg dummy;
                CHECK(t_alloc(&dummy, scs[ci].fmt, scs[ci].w, scs[ci].h, 0, -1), "alloc dummy");
                CHECK(qn_decode_slice(buf, n, sc, &dummy.d) == QN_ERR_ARGUMENT, "slice index out of range");
                t_free(&dummy);
            }
            t_free(&full);
            free(buf); buf = NULL;
            t_free(&im); l_free(&l);
        }
    }

    return 0;
}

static int decode_expect_error(const uint8_t *buf, size_t n, uint32_t format, const limg *l)
{
    timg out;
    int e;
    if (!t_alloc(&out, format, l->w, l->h, 0, -1)) return -1001;
    out.d.width = 0u;
    out.d.height = 0u;
    e = qn_decode(buf, n, &out.d, NULL);
    t_free(&out);
    return e;
}

static int test_errors(void)
{
    limg l;
    timg im;
    qn_options o;
    uint8_t *buf = NULL;
    uint8_t *tmp;
    size_t n = 0, bound, nn;
    int e;
    int i;
    if (!l_alloc(&l, 0, 0, 0, 17, 5)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x03, 2)) return 1;
    qn_options_default(&o);
    e = encode_buf(&im, &o, &buf, &n);
    REQUIRE(e == 0, "errors baseline encode %d", e);
    bound = qn_encode_bound(&im.d);
    CHECK(bound >= n, "bound %lu >= n %lu", (unsigned long)bound, (unsigned long)n);
    tmp = (uint8_t *)malloc(bound + 64u);
    REQUIRE(tmp != NULL, "tmp alloc");

    /* ---- 参数与容量 ---- */
    CHECK(qn_encode(NULL, tmp, bound, &nn) == QN_ERR_ARGUMENT, "encode null src");
    CHECK(qn_encode(&im.d, NULL, bound, &nn) == QN_ERR_ARGUMENT, "encode null dst");
    CHECK(qn_encode(&im.d, tmp, 0u, &nn) == QN_ERR_CAPACITY, "encode cap 0");
    CHECK(qn_encode(&im.d, tmp, n - 1u, &nn) == QN_ERR_CAPACITY, "encode cap n-1");
    CHECK(qn_encode(&im.d, tmp, n, &nn) == QN_OK && nn == n, "encode cap exactly n");
    CHECK(qn_encode(&im.d, tmp, bound, &nn) == QN_OK && nn == n, "encode cap bound");
    CHECK(qn_encode_bound(NULL) == 0u, "bound null");
    CHECK(qn_error_str(QN_ERR_TRUNCATED) != NULL && strcmp(qn_error_str(9999), "unknown") == 0,
          "error strings");

    /* ---- 非法选项 ---- */
#define BADOPT(code, text) do { qn_options bad = o; code; im.d.options = bad; \
    e = qn_encode(&im.d, tmp, bound, &nn); \
    CHECK(e == QN_ERR_OPTION, "invalid option %s gave %d", text, e); } while (0)
    BADOPT(bad.dict = 3u, "dict=3");
    BADOPT(bad.diff2 = 2u, "diff2=2");
    BADOPT(bad.rgb_transform = 2u, "transform=2");
    BADOPT(bad.pred420 = QN_PRED_UP, "pred420 on RGB");
    BADOPT(bad.pred420 = 6u, "pred420=6");
    BADOPT(bad.long_match = 2u, "long_match=2");
    BADOPT(bad.tag_group = 8u, "tag_group=8");
    BADOPT(bad.tag_group = 24u, "tag_group=24");
    BADOPT(bad.tag_group = 48u, "tag_group=48");
    BADOPT(bad.swar = 2u, "swar=2");
    BADOPT(bad.reserved[0] = 1u, "reserved[0]=1");
    BADOPT(bad.reserved[6] = 1u, "reserved[6]=1");
#undef BADOPT
    im.d.options = o;
    CHECK(qn_encode(&im.d, tmp, bound, &nn) == QN_OK, "restore options");

    /* YUV 选项约束 */
    {
        limg ly;
        timg iy;
        qn_options by;
        size_t bn = 0, bbound;
        uint8_t *bt = NULL;
        if (!l_alloc(&ly, 1, 2, 0, 18, 6)) return 1;
        l_fill_random(&ly);
        if (!t_prepare(&iy, &ly, 0xD0, 0)) return 1;
        qn_options_default(&by);
        bbound = qn_encode_bound(&iy.d);
        bt = (uint8_t *)malloc(bbound);
        by.rgb_transform = 1u;
        iy.d.options = by;
        CHECK(qn_encode(&iy.d, bt, bbound, &bn) == QN_ERR_OPTION, "YUV rgb_transform");
        qn_options_default(&by);
        by.pred420 = QN_PRED_UP;
        iy.d.options = by;
        CHECK(qn_encode(&iy.d, bt, bbound, &bn) == QN_OK, "I420 pred420 UP valid");
        by.slice_rows = 1u;
        iy.d.options = by;
        CHECK(qn_encode(&iy.d, bt, bbound, &bn) == QN_ERR_OPTION, "I420 odd slice_rows");
        qn_options_default(&by);
        by.pred420 = 6u;
        iy.d.options = by;
        CHECK(qn_encode(&iy.d, bt, bbound, &bn) == QN_ERR_OPTION, "I420 pred420=6");
        qn_options_default(&by);
        by.dict = 3u;
        iy.d.options = by;
        CHECK(qn_encode(&iy.d, bt, bbound, &bn) == QN_ERR_OPTION, "I420 dict=3");
        free(bt);
        t_free(&iy);
        l_free(&ly);
    }

    /* ---- 非法 format / 尺寸 / stride / capacity / 空平面 ---- */
    {
        qn_desc d2;
        uint32_t badfmts[] = {0x00u, 0x1Fu, 0x20u, 0x60u, 0x7Fu, 0x8Cu, 0x8Du, 0x94u, 0x95u,
                              0x100u, 0xFFFFFFFFu};
        for (i = 0; i < (int)(sizeof badfmts / sizeof badfmts[0]); ++i) {
            d2 = im.d;
            d2.format = badfmts[i];
            CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_FORMAT, "bad format 0x%X", badfmts[i]);
            d2 = im.d;
            d2.format = badfmts[i];
            CHECK(qn_encode_bound(&d2) == 0u, "bound bad format 0x%X", badfmts[i]);
        }
        d2 = im.d; d2.width = 0u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_DIMENSION, "width 0");
        d2 = im.d; d2.height = 0u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_DIMENSION, "height 0");
        d2 = im.d; d2.width = 65536u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_DIMENSION, "width too large");
        d2 = im.d; d2.height = 65536u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_DIMENSION, "height too large");
        d2 = im.d; d2.planes[0].stride = 50u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_STRIDE, "stride too small");
        d2 = im.d; d2.planes[0].capacity = 1u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_CAPACITY, "capacity too small");
        d2 = im.d; d2.planes[0].data = NULL;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_ERR_ARGUMENT, "null plane");
        d2 = im.d; d2.planes[0].capacity = 0u;
        CHECK(qn_encode(&d2, tmp, bound, &nn) == QN_OK, "capacity 0 skips check");
    }
    {
        timg ti;
        qn_desc d2;
        if (!t_alloc(&ti, 0x88, 17, 4, 0, -1)) return 1;
        CHECK(qn_encode(&ti.d, tmp, bound, &nn) == QN_ERR_DIMENSION, "YUYV odd width");
        t_free(&ti);
        if (!t_alloc(&ti, 0x90, 18, 5, 0, -1)) return 1;
        CHECK(qn_encode(&ti.d, tmp, bound, &nn) == QN_ERR_DIMENSION, "packed420 odd height");
        t_free(&ti);
        if (!t_alloc(&ti, 0x90, 17, 4, 0, -1)) return 1;
        CHECK(qn_encode(&ti.d, tmp, bound, &nn) == QN_ERR_DIMENSION, "packed420 odd width");
        t_free(&ti);
        if (!t_alloc(&ti, 0x90, 18, 4, 0, -1)) return 1;
        CHECK(qn_encode_bound(&ti.d) > 0u, "valid packed420 bound");
        t_free(&ti);
        /* I420 多平面错误 */
        t_free(&im); l_free(&l);
        if (!l_alloc(&l, 1, 2, 0, 18, 6)) return 1;
        l_fill_random(&l);
        if (!t_prepare(&im, &l, 0xD0, 2)) return 1;
        qn_options_default(&o);
        {
            size_t ibound = qn_encode_bound(&im.d);
            uint8_t *ib = (uint8_t *)malloc(ibound);
            e = qn_encode(&im.d, ib, ibound, &nn);
            CHECK(e == QN_OK, "i420 baseline encode %d", e);
            d2 = im.d; d2.planes[1].stride = im.rb[1] - 1u;
            CHECK(qn_encode(&d2, ib, ibound, &nn) == QN_ERR_STRIDE, "i420 chroma stride");
            d2 = im.d; d2.planes[2].capacity = 3u;
            CHECK(qn_encode(&d2, ib, ibound, &nn) == QN_ERR_CAPACITY, "i420 chroma capacity");
            d2 = im.d; d2.planes[1].data = NULL;
            CHECK(qn_encode(&d2, ib, ibound, &nn) == QN_ERR_ARGUMENT, "i420 chroma null");
            free(ib);
        }
        t_free(&im);
        l_free(&l);
    }
    /* 恢复 RGB 基线 im/l 已被替换；重编码供解码错误测试 */
    if (!l_alloc(&l, 0, 0, 0, 17, 5)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x03, 2)) return 1;
    qn_options_default(&o);
    free(buf); buf = NULL;
    e = encode_buf(&im, &o, &buf, &n);
    REQUIRE(e == 0, "reencode baseline %d", e);

    /* ---- 解码头损坏与截断 ---- */
    {
        timg out;
        if (!t_alloc(&out, 0x03, 17, 5, 0, -1)) return 1;
        for (i = 0; i < 32; ++i) {
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(buf, (size_t)i, &out.d, NULL) != QN_OK, "short header %d", i);
        }
        {
            uint8_t *mut = (uint8_t *)malloc(n + 8u);
            memcpy(mut, buf, n);
            mut[0] ^= 1u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_MAGIC, "bad magic");
            memcpy(mut, buf, n); mut[4] = 2u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_VERSION, "bad version");
            memcpy(mut, buf, n); mut[5] = 2u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "bad model");
            memcpy(mut, buf, n); mut[6] = 3u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "bad sampling");
            memcpy(mut, buf, n); mut[7] = 2u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "bad alpha");
            memcpy(mut, buf, n); t_wr32(mut + 8, 0u); out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_DIMENSION, "header width 0");
            memcpy(mut, buf, n); t_wr32(mut + 12, 0u); out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_DIMENSION, "header height 0");
            memcpy(mut, buf, n); mut[21] = 1u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "reserved 21");
            memcpy(mut, buf, n); mut[28] = 1u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "reserved 28");
            memcpy(mut, buf, n); t_wr32(mut + 16, t_rd32(buf + 16) | (1u << 10));
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "flags reserved bit");
            memcpy(mut, buf, n); t_wr32(mut + 16, (t_rd32(buf + 16) & ~3u) | 3u);
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "flags dict=3");
            memcpy(mut, buf, n); t_wr32(mut + 16, t_rd32(buf + 16) | 0x300u);
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "flags tag_group code 3");
            memcpy(mut, buf, n); t_wr32(mut + 16, t_rd32(buf + 16) | (1u << 4));
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "flags pred420 on RGB");
            memcpy(mut, buf, n); t_wr32(mut + 24, t_rd32(buf + 24) + 1u);
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "total_tags + 1");
            memcpy(mut, buf, n); t_wr32(mut + 24, t_rd32(buf + 24) - 1u);
            out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "total_tags - 1");
            memcpy(mut, buf, n); mut[n] = 0u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n + 1u, &out.d, NULL) == QN_ERR_TRAILING, "trailing byte");
            free(mut);
        }
        /* 非法首标签与未初始化字典引用：修改载荷首字节 */
        {
            uint8_t *mut = (uint8_t *)malloc(n);
            memcpy(mut, buf, n);
            mut[32] = 0x06u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "invalid tag 0x06");
            memcpy(mut, buf, n);
            mut[32] = 0x40u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_INDEX, "uninitialized INDEX");
            memcpy(mut, buf, n);
            mut[32] = 0x05u; out.d.width = 0u; out.d.height = 0u;
            CHECK(qn_decode(mut, n, &out.d, NULL) == QN_ERR_CORRUPT, "LM without flag");
            free(mut);
        }
        /* 所有前缀截断都失败 */
        {
            size_t cut;
            int all_fail = 1;
            for (cut = 0; cut < n; ++cut) {
                out.d.width = 0u; out.d.height = 0u;
                e = qn_decode(buf, cut, &out.d, NULL);
                if (e == QN_OK) { all_fail = 0; fprintf(stderr, "FAIL prefix %lu decoded\n", (unsigned long)cut); break; }
            }
            CHECK(all_fail, "all %lu prefixes must fail", (unsigned long)n);
        }
        t_free(&out);
    }

    /* ---- 解码 dst 参数错误：格式不符、尺寸不符、stride/capacity、空指针 ---- */
    {
        timg out;
        qn_desc d2;
        size_t consumed = 123u;
        uint8_t *saved;
        CHECK(qn_decode(NULL, n, NULL, NULL) == QN_ERR_ARGUMENT, "decode null args");
        if (!t_alloc(&out, 0x03, 17, 5, 0, -1)) return 1;
        CHECK(qn_decode(buf, n, NULL, NULL) == QN_ERR_ARGUMENT, "decode null dst");
        out.d.width = 0u; out.d.height = 0u; out.d.options.swar = 0u;
        e = qn_decode(buf, n, &out.d, &consumed);
        CHECK(e == QN_OK && consumed == n, "decode consumed == src_size (%d, %lu)", e, (unsigned long)consumed);
        CHECK(qn_decode(buf, n, &out.d, &consumed) == QN_OK, "decode again with existing dims");
        t_free(&out);
        /* 目标格式模型/采样/alpha 不符 */
        CHECK(decode_expect_error(buf, n, 0x04, &l) == QN_ERR_FORMAT, "RGB->RGBA target mismatch");
        CHECK(decode_expect_error(buf, n, 0x80, &l) == QN_ERR_FORMAT, "RGB->YUV target mismatch");
        t_free(&im); l_free(&l);
        if (!l_alloc(&l, 1, 2, 0, 18, 6)) return 1;
        l_fill_random(&l);
        if (!t_prepare(&im, &l, 0xD0, 0)) return 1;
        qn_options_default(&o);
        free(buf); buf = NULL;
        e = encode_buf(&im, &o, &buf, &n);
        REQUIRE(e == 0, "i420 encode %d", e);
        CHECK(decode_expect_error(buf, n, 0xC0, &l) == QN_ERR_FORMAT, "I420->I444 mismatch");
        CHECK(decode_expect_error(buf, n, 0xD4, &l) == QN_ERR_FORMAT, "I420->YUVA420 mismatch");
        CHECK(decode_check(buf, n, 0xB0, &l, 0, 0, "I420->NV12", NULL) == QN_OK, "I420->NV12 valid");
        t_free(&im); l_free(&l);
        /* dst 尺寸/stride/capacity */
        if (!l_alloc(&l, 0, 0, 0, 17, 5)) return 1;
        l_fill_random(&l);
        if (!t_prepare(&im, &l, 0x03, 0)) return 1;
        free(buf); buf = NULL;
        e = encode_buf(&im, &o, &buf, &n);
        REQUIRE(e == 0, "rgb reencode %d", e);
        if (!t_alloc(&out, 0x03, 17, 5, 0, -1)) return 1;
        out.d.width = 16u; out.d.height = 5u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_ERR_DIMENSION, "dst width mismatch");
        out.d.width = 0u; out.d.height = 4u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_ERR_DIMENSION, "dst only height nonzero");
        out.d.width = 0u; out.d.height = 0u; out.d.options.swar = 0u;
        d2 = out.d; d2.format = 0x00u;
        CHECK(qn_decode(buf, n, &d2, NULL) == QN_ERR_FORMAT, "dst invalid format");
        out.d.planes[0].stride = 50u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_ERR_STRIDE, "dst stride too small");
        out.d.planes[0].stride = 51u;
        out.d.planes[0].capacity = 2u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_ERR_CAPACITY, "dst capacity too small");
        out.d.planes[0].capacity = 0u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_OK, "dst capacity 0 skip");
        saved = out.d.planes[0].data;
        out.d.planes[0].data = NULL;
        out.d.planes[0].capacity = 0u;
        CHECK(qn_decode(buf, n, &out.d, NULL) == QN_ERR_ARGUMENT, "dst null plane");
        out.d.planes[0].data = saved;
        t_free(&out);
        t_free(&im); l_free(&l);
    }

    /* ---- qn_decode_info / qn_decode_slice 错误 ---- */
    {
        qn_info info;
        CHECK(qn_decode_info(NULL, 32, &info) == QN_ERR_ARGUMENT, "info null src");
        CHECK(qn_decode_info(buf, 10, &info) == QN_ERR_TRUNCATED, "info short");
        CHECK(qn_decode_info(buf, n, NULL) == QN_ERR_ARGUMENT, "info null dst");
        CHECK(qn_decode_slice(buf, n, 1u, NULL) == QN_ERR_ARGUMENT, "slice null dst");
    }

    free(tmp);
    free(buf);
    t_free(&im);
    l_free(&l);
    return 0;
}

static size_t craft_header(uint8_t *h, int model, int sampling, int alpha, int w, int hh,
                           uint32_t flags, int slice_rows, uint32_t total_tags)
{
    memset(h, 0, 32);
    h[0] = 'Q'; h[1] = 'N'; h[2] = 'X'; h[3] = 'T';
    h[4] = 1u;
    h[5] = (uint8_t)model;
    h[6] = (uint8_t)sampling;
    h[7] = (uint8_t)alpha;
    t_wr32(h + 8, (uint32_t)w);
    t_wr32(h + 12, (uint32_t)hh);
    t_wr32(h + 16, flags);
    h[20] = (uint8_t)slice_rows;
    t_wr32(h + 24, total_tags);
    return 32u;
}

static int craft_decode(const uint8_t *st, size_t n, uint32_t format, int w, int h,
                        int swar, timg *out)
{
    int e;
    if (!t_alloc(out, format, w, h, 0, -1)) return -1001;
    out->d.width = 0u;
    out->d.height = 0u;
    out->d.options.swar = (uint8_t)(swar ? 1 : 0);
    e = qn_decode(st, n, &out->d, NULL);
    if (e != QN_OK) t_free(out);
    return e;
}

static int test_crafted(void)
{
    uint8_t st[512];
    timg out;
    limg l;
    timg im;
    qn_options o;
    uint8_t *buf = NULL;
    size_t n = 0;
    int e, i;
    size_t p;

    /* ---- RUN：三块全 0 的手写流应等于编码器输出 ---- */
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x00u; st[p++] = 0x00u; st[p++] = 0x00u;
    e = craft_decode(st, p, 0x03, 16, 1, 0, &out);
    CHECK(e == QN_OK, "craft RUN decode %d", e);
    if (e == QN_OK) {
        int ok = 1;
        for (i = 0; i < 16; ++i)
            if (t_get(&out, 0, i, 0) != 0u || t_get(&out, 1, i, 0) != 0u ||
                t_get(&out, 2, i, 0) != 0u) ok = 0;
        CHECK(ok, "craft RUN values");
        t_free(&out);
    }
    if (!l_alloc(&l, 0, 0, 0, 16, 1)) return 1;
    memset(l.p[0], 0, 16); memset(l.p[1], 0, 16); memset(l.p[2], 0, 16);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    qn_options_default(&o);
    o.dict = QN_DICT_NONE;
    e = encode_buf(&im, &o, &buf, &n);
    CHECK(e == 0 && n == p && memcmp(buf, st, p) == 0, "craft RUN equals encoder bytes");
    free(buf); buf = NULL;
    t_free(&im); l_free(&l);

    /* ---- 未初始化 INDEX：direct 与 none 均须 QN_ERR_INDEX ---- */
    p = craft_header(st, 0, 0, 0, 16, 1, 0x5u, 0, 3u);
    st[p++] = 0x40u; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_INDEX, "craft INDEX direct invalid");
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x40u; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_INDEX, "craft INDEX none invalid");
    p = craft_header(st, 0, 0, 0, 16, 1, 0x5u, 0, 3u);
    st[p++] = 0x7Fu; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_INDEX, "craft INDEX slot63 invalid");

    /* ---- DIFF2：零残差 + 手算残差循环 [1,-2,0,-1]（字节 0xC9） ---- */
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x01u; st[p++] = 0; st[p++] = 0; st[p++] = 0; st[p++] = 0;
    st[p++] = 0x00u; st[p++] = 0x00u;
    e = craft_decode(st, p, 0x03, 16, 1, 0, &out);
    CHECK(e == QN_OK, "craft DIFF2 zero decode %d", e);
    if (e == QN_OK) {
        int ok = 1, P = 0;
        for (i = 0; i < 16; ++i)
            if (t_get(&out, 0, i, 0) != 0u || t_get(&out, 1, i, 0) != 0u ||
                t_get(&out, 2, i, 0) != 0u) ok = 0;
        (void)P;
        CHECK(ok, "craft DIFF2 zero values");
        t_free(&out);
    }
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x01u;
    st[p++] = 0xC9u; st[p++] = 0xC9u; st[p++] = 0xC9u; st[p++] = 0xC9u;
    st[p++] = 0x00u; st[p++] = 0x00u;
    for (i = 0; i < 2; ++i) {
        static const int d[4] = {1, -2, 0, -1};
        int P = 0, k, ok = 1;
        e = craft_decode(st, p, 0x03, 16, 1, i, &out);
        CHECK(e == QN_OK, "craft DIFF2 pattern decode swar=%d err=%d", i, e);
        if (e != QN_OK) continue;
        for (k = 0; k < 16; ++k) {
            P = (P + d[k & 3]) & 255;
            if (t_get(&out, 0, k, 0) != (uint8_t)P) ok = 0;
            if (t_get(&out, 1, k, 0) != 0u || t_get(&out, 2, k, 0) != 0u) ok = 0;
        }
        CHECK(ok, "craft DIFF2 pattern values swar=%d", i);
        t_free(&out);
    }

    /* ---- DIFF4：全 0xF nibble（残差 -1）与全 0x8（残差 -8，跨字节进位回归） ---- */
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x02u;
    for (i = 0; i < 8; ++i) st[p++] = 0xFFu;
    st[p++] = 0x00u; st[p++] = 0x00u;
    for (i = 0; i < 2; ++i) {
        int k, ok = 1;
        e = craft_decode(st, p, 0x03, 16, 1, i, &out);
        CHECK(e == QN_OK, "craft DIFF4 -1 decode swar=%d err=%d", i, e);
        if (e != QN_OK) continue;
        for (k = 0; k < 16; ++k) {
            if (t_get(&out, 0, k, 0) != (uint8_t)(255 - k)) ok = 0;
            if (t_get(&out, 1, k, 0) != 0u || t_get(&out, 2, k, 0) != 0u) ok = 0;
        }
        CHECK(ok, "craft DIFF4 -1 values swar=%d", i);
        t_free(&out);
    }
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x02u;
    for (i = 0; i < 8; ++i) st[p++] = 0x88u;
    st[p++] = 0x00u; st[p++] = 0x00u;
    for (i = 0; i < 2; ++i) {
        int k, ok = 1;
        e = craft_decode(st, p, 0x03, 16, 1, i, &out);
        CHECK(e == QN_OK, "craft DIFF4 -8 decode swar=%d err=%d", i, e);
        if (e != QN_OK) continue;
        for (k = 0; k < 16; ++k) {
            int want = (256 - 8 * (k + 1)) & 255;
            if (t_get(&out, 0, k, 0) != (uint8_t)want) ok = 0;
            if (t_get(&out, 1, k, 0) != 0u || t_get(&out, 2, k, 0) != 0u) ok = 0;
        }
        CHECK(ok, "craft DIFF4 -8 values (SWAR carry) swar=%d", i);
        t_free(&out);
    }
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x01u;
    st[p++] = 0xAAu; st[p++] = 0xAAu; st[p++] = 0xAAu; st[p++] = 0xAAu;
    st[p++] = 0x00u; st[p++] = 0x00u;
    for (i = 0; i < 2; ++i) {
        int k, ok = 1;
        e = craft_decode(st, p, 0x03, 16, 1, i, &out);
        CHECK(e == QN_OK, "craft DIFF2 -2 decode swar=%d err=%d", i, e);
        if (e != QN_OK) continue;
        for (k = 0; k < 16; ++k) {
            int want = (256 - 2 * (k + 1)) & 255;
            if (t_get(&out, 0, k, 0) != (uint8_t)want) ok = 0;
            if (t_get(&out, 1, k, 0) != 0u || t_get(&out, 2, k, 0) != 0u) ok = 0;
        }
        CHECK(ok, "craft DIFF2 -2 values (SWAR carry) swar=%d", i);
        t_free(&out);
    }

    /* ---- diff2 关闭时 DIFF2 标签非法；未知标签非法 ---- */
    p = craft_header(st, 0, 0, 0, 16, 1, 0x0u, 0, 3u);
    st[p++] = 0x01u; st[p++] = 0; st[p++] = 0; st[p++] = 0; st[p++] = 0;
    st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_CORRUPT, "DIFF2 when diff2 off");
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x3Fu; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_CORRUPT, "unknown tag 0x3F");
    p = craft_header(st, 0, 0, 0, 16, 1, 0x4u, 0, 3u);
    st[p++] = 0x80u; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 16, 1, 0, &out) == QN_ERR_CORRUPT, "unknown tag 0x80");

    /* ---- 手写 LM：零图与 RAW 图案复制（不含编码器） ---- */
    p = craft_header(st, 0, 0, 0, 96, 1, 0x84u, 0, 7u);
    st[p++] = 0x00u; st[p++] = 0x00u; st[p++] = 0x00u;
    st[p++] = 0x05u; st[p++] = 0x04u;
    st[p++] = 0x00u; st[p++] = 0x00u; st[p++] = 0x00u;
    e = craft_decode(st, p, 0x03, 96, 1, 0, &out);
    CHECK(e == QN_OK, "craft LM zero decode %d", e);
    if (e == QN_OK) {
        int x, ok = 1;
        for (x = 0; x < 96; ++x)
            if (t_get(&out, 0, x, 0) || t_get(&out, 1, x, 0) || t_get(&out, 2, x, 0)) ok = 0;
        CHECK(ok, "craft LM zero values");
        t_free(&out);
    }
    {
        uint8_t A[16], Bv[16], Cv[16];
        int round;
        for (i = 0; i < 16; ++i) { A[i] = (uint8_t)(i * 13 + 3); Bv[i] = (uint8_t)(250 - i * 5); Cv[i] = (uint8_t)(i ^ 0x5A); }
        for (round = 0; round < 3; ++round) {
            p = craft_header(st, 0, 0, 0, 96, 1, 0x84u, 0, 7u);
            for (i = 0; i < 3; ++i) {
                st[p++] = 0x03u;
                if (i == 0) memcpy(st + p, A, 16);
                else if (i == 1) memcpy(st + p, Bv, 16);
                else memcpy(st + p, Cv, 16);
                p += 16;
            }
            st[p++] = 0x05u;
            st[p++] = (uint8_t)(round == 0 ? 4 : (round == 1 ? 0 : 5));
            for (i = 0; i < 3; ++i) {
                st[p++] = 0x03u;
                if (i == 0) memcpy(st + p, A, 16);
                else if (i == 1) memcpy(st + p, Bv, 16);
                else memcpy(st + p, Cv, 16);
                p += 16;
            }
            if (round == 0) {
                int x, k, ok = 1;
                e = craft_decode(st, p, 0x03, 96, 1, 0, &out);
                CHECK(e == QN_OK, "craft LM raw decode %d", e);
                if (e != QN_OK) continue;
                for (x = 0; x < 96; ++x) {
                    k = x & 15;
                    if (t_get(&out, 0, x, 0) != A[k]) ok = 0;
                    if (t_get(&out, 1, x, 0) != Bv[k]) ok = 0;
                    if (t_get(&out, 2, x, 0) != Cv[k]) ok = 0;
                }
                CHECK(ok, "craft LM raw values");
                t_free(&out);
            } else {
                CHECK(craft_decode(st, p, 0x03, 96, 1, 0, &out) == QN_ERR_CORRUPT,
                      "craft LM bad count round %d", round);
            }
        }
    }
    /* LM 标签在 long_match=0 时必须非法 */
    p = craft_header(st, 0, 0, 0, 96, 1, 0x04u, 0, 7u);
    st[p++] = 0x00u; st[p++] = 0x00u; st[p++] = 0x00u;
    st[p++] = 0x05u; st[p++] = 0x04u;
    st[p++] = 0x00u; st[p++] = 0x00u; st[p++] = 0x00u;
    CHECK(craft_decode(st, p, 0x03, 96, 1, 0, &out) == QN_ERR_CORRUPT, "LM tag without flag");

    /* ---- Slice 目录损坏 ---- */
    if (!l_alloc(&l, 0, 0, 0, 17, 17)) return 1;
    l_fill_random(&l);
    if (!t_prepare(&im, &l, 0x03, 0)) return 1;
    qn_options_default(&o);
    o.slice_rows = 8u;
    e = encode_buf(&im, &o, &buf, &n);
    REQUIRE(e == 0, "slice craft encode %d", e);
    {
        uint8_t *mut = (uint8_t *)malloc(n + 8u);
        uint32_t sc = t_rd32(buf + 32);
        CHECK(sc == 3u, "slice count 3 got %u", sc);
        memcpy(mut, buf, n); t_wr32(mut + 32, sc + 1u);
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) == QN_ERR_CORRUPT, "slice count corrupt");
        memcpy(mut, buf, n); mut[36] ^= 1u;
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) == QN_ERR_CORRUPT, "slice offset corrupt");
        memcpy(mut, buf, n); t_wr32(mut + 40, t_rd32(buf + 40) + 1u);
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) == QN_ERR_CORRUPT, "slice len corrupt");
        memcpy(mut, buf, n); t_wr32(mut + 36 + 8 * 2u + 4u, t_rd32(buf + 36 + 8 * 2u + 4u) + 1u);
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) != QN_OK, "last slice len too long");
        memcpy(mut, buf, n); mut[20] = 16u;
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) == QN_ERR_CORRUPT, "slice rows vs directory count");
        memcpy(mut, buf, n); mut[32 + 4 + 8 * 3] = 0x06u;
        CHECK(craft_decode(mut, n, 0x03, 17, 17, 0, &out) == QN_ERR_CORRUPT, "slice payload tag corruption");
        CHECK(craft_decode(buf, n - 1u, 0x03, 17, 17, 0, &out) != QN_OK, "slice truncated by 1");
        free(mut);
    }
    free(buf); buf = NULL;
    t_free(&im); l_free(&l);

    return 0;
}

int main(void)
{
    test_format_table();
    test_header_baseline();
    test_basic_roundtrips();
    test_layout_matrix();
    if (g_fails == 0) {
        test_variants();
        test_semantics();
        test_errors();
        test_crafted();
    } else {
        printf("early failures: skipping remaining groups\n");
    }
    printf("%d checks, %d failures\n", g_checks, g_fails);
    return g_fails ? 1 : 0;
}
