#include "qoi_next_proto.h"

#include <limits.h>
#include <string.h>

#define QN_VERSION 1u
#define QN_MAX_DIM 65535u

enum {
    QN_TAG_RUN = 0x00,
    QN_TAG_DIFF2 = 0x01,
    QN_TAG_DIFF4 = 0x02,
    QN_TAG_RAW = 0x03,
    QN_TAG_TAIL = 0x04,
    QN_TAG_LM = 0x05,
    QN_TAG_INDEX = 0x40
};

#define QN_FLAG_MASK 0x3FFu

typedef struct qn_fmt {
    uint8_t model;
    uint8_t layout;    /* 0 packed, 1 semi-planar, 2 planar */
    uint8_t sampling;  /* 0 4:4:4, 1 4:2:2, 2 4:2:0 */
    uint8_t alpha;
    uint8_t order;     /* RGB: 1..30；YUV: 0..3 */
    uint8_t channels;  /* RGB: 3 或 4 */
    uint8_t perm[4];   /* RGB 各字节/平面上的逻辑通道：0=R,1=G,2=B,3=A */
} qn_fmt;

typedef struct qn_cfg {
    uint32_t width, height;
    uint32_t cw, ch;
    uint32_t gw, gh;
    uint32_t groups_x, group_rows;
    uint8_t model, sampling, alpha, nstreams;
    qn_options opt;
} qn_cfg;

typedef struct qn_img {
    uint8_t *plane[5];
    size_t stride[5];
    uint32_t width, height;
    uint32_t cw, ch;
    qn_fmt fmt;
} qn_img;

typedef struct qn_block {
    uint8_t stream; /* 编码流编号：0..nstreams-1 */
    uint8_t kind;   /* 0 亮度/RGB 网格，1 色度网格 */
    uint8_t slot;   /* 左值行槽：4:2:0 亮度与 A 用 0=上行、1=下行 */
    uint8_t lower;  /* 1 表示 4:2:0 下行 Y 的 2D 预测对象 */
    uint8_t len;    /* 有效样本数 1..16 */
    uint32_t x, y;  /* 该分量网格内的起始坐标 */
} qn_block;

#define QN_MAX_BLOCKS 10

/* 规范表 1..30 的排列；0xFF 填充 3 通道项的第 4 字节。 */
static const uint8_t qn_rgb_perms[32][4] = {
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

static int qn_fmt_parse(uint32_t f, qn_fmt *out)
{
    memset(out, 0, sizeof *out);
    if (f > 0xFFu) return 0;
    if ((f & 0x80u) == 0) {
        uint32_t layout = (f >> 5) & 3u;
        uint32_t order = f & 31u;
        if (layout != 0u && layout != 2u) return 0;
        if (order < 1u || order > 30u) return 0;
        out->model = QN_MODEL_RGB;
        out->layout = (uint8_t)(layout == 0u ? 0u : 2u);
        out->sampling = 0;
        out->order = (uint8_t)order;
        memcpy(out->perm, qn_rgb_perms[order], 4);
        out->alpha = (uint8_t)(out->perm[3] != 0xFF);
        out->channels = (uint8_t)(out->alpha ? 4u : 3u);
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
        out->model = QN_MODEL_YUV;
        out->layout = (uint8_t)layout;
        out->sampling = (uint8_t)sampling;
        out->alpha = (uint8_t)alpha;
        out->order = (uint8_t)order;
        out->channels = 3;
        return 1;
    }
}

static uint32_t qn_cw(uint32_t w, uint8_t sampling)
{
    return sampling == 0 ? w : (w + 1u) / 2u;
}

static uint32_t qn_ch(uint32_t h, uint8_t sampling)
{
    return sampling == 2 ? (h + 1u) / 2u : h;
}

static void qn_cfg_set(qn_cfg *c, uint8_t model, uint8_t sampling, uint8_t alpha,
                       uint32_t width, uint32_t height, const qn_options *opt)
{
    memset(c, 0, sizeof *c);
    c->width = width;
    c->height = height;
    c->model = model;
    c->sampling = sampling;
    c->alpha = alpha;
    c->nstreams = (uint8_t)(3u + alpha);
    c->opt = *opt;
    c->cw = qn_cw(width, sampling);
    c->ch = qn_ch(height, sampling);
    c->gw = sampling == 0 ? 16u : 32u;
    c->gh = sampling == 2 ? 2u : 1u;
    c->groups_x = (uint32_t)(((uint64_t)width + c->gw - 1u) / c->gw);
    c->group_rows = sampling == 2 ? (uint32_t)(((uint64_t)height + 1u) / 2u) : height;
}

static int qn_validate_options(const qn_options *o, uint8_t model, uint8_t sampling)
{
    int i;
    for (i = 0; i < 7; ++i)
        if (o->reserved[i] != 0) return QN_ERR_OPTION;
    if (o->dict > 2u || o->diff2 > 1u || o->rgb_transform > 1u ||
        o->long_match > 1u || o->swar > 1u || o->pred420 > 5u)
        return QN_ERR_OPTION;
    if (o->tag_group != 0u && o->tag_group != 16u && o->tag_group != 32u)
        return QN_ERR_OPTION;
    if (o->rgb_transform && model != QN_MODEL_RGB) return QN_ERR_OPTION;
    if (o->pred420 != 0 && !(model == QN_MODEL_YUV && sampling == QN_SAMPLING_420))
        return QN_ERR_OPTION;
    if (o->slice_rows != 0 && sampling == QN_SAMPLING_420 && (o->slice_rows & 1u))
        return QN_ERR_OPTION;
    return QN_OK;
}

/* 每平面行字节数与行数；返回平面数。 */
static int qn_layout_shape(const qn_fmt *f, uint32_t w, uint32_t h,
                           size_t rb[5], size_t rows[5])
{
    uint32_t cw = qn_cw(w, f->sampling);
    uint32_t ch = qn_ch(h, f->sampling);
    int i, np = 0;
    for (i = 0; i < 5; ++i) { rb[i] = 0; rows[i] = 0; }
    if (f->model == QN_MODEL_RGB) {
        if (f->layout == 0) {
            rb[0] = (size_t)w * f->channels;
            rows[0] = h;
            np = 1;
        } else {
            for (i = 0; i < f->channels; ++i) { rb[i] = w; rows[i] = h; }
            np = f->channels;
        }
        return np;
    }
    if (f->layout == 2) {
        rb[0] = w; rows[0] = h;
        rb[1] = cw; rows[1] = ch;
        rb[2] = cw; rows[2] = ch;
        np = 3;
        if (f->alpha) { rb[3] = w; rows[3] = h; np = 4; }
    } else if (f->layout == 1) {
        rb[0] = w; rows[0] = h;
        rb[1] = (size_t)cw * 2u; rows[1] = ch;
        np = 2;
        if (f->alpha) { rb[2] = w; rows[2] = h; np = 3; }
    } else {
        if (f->sampling == 0) rb[0] = (size_t)w * (f->alpha ? 4u : 3u);
        else if (f->sampling == 1) rb[0] = (size_t)(w / 2u) * 4u;
        else rb[0] = (size_t)(w / 2u) * 6u;
        rows[0] = f->sampling == 2 ? (h / 2u) : h;
        np = 1;
    }
    return np;
}

static int qn_bind_desc(const qn_desc *d, qn_img *im, qn_fmt *f)
{
    size_t rb[5], rows[5];
    int i, np;
    if (!d) return QN_ERR_ARGUMENT;
    if (d->width == 0 || d->height == 0 || d->width > QN_MAX_DIM || d->height > QN_MAX_DIM)
        return QN_ERR_DIMENSION;
    if (!qn_fmt_parse(d->format, f)) return QN_ERR_FORMAT;
    if (f->model == QN_MODEL_YUV && f->layout == 0) {
        if (f->sampling == 1 && (d->width & 1u)) return QN_ERR_DIMENSION;
        if (f->sampling == 2 && ((d->width & 1u) || (d->height & 1u))) return QN_ERR_DIMENSION;
    }
    np = qn_layout_shape(f, d->width, d->height, rb, rows);
    for (i = 0; i < np; ++i) {
        uint64_t need;
        if (!d->planes[i].data) return QN_ERR_ARGUMENT;
        if (d->planes[i].stride < rb[i]) return QN_ERR_STRIDE;
        if (d->planes[i].capacity == 0) continue;
        if (rows[i] > 1 && d->planes[i].stride > UINT64_MAX / (rows[i] - 1))
            return QN_ERR_OVERFLOW;
        need = (uint64_t)(rows[i] - 1) * d->planes[i].stride + rb[i];
        if (need > SIZE_MAX) return QN_ERR_OVERFLOW;
        if (d->planes[i].capacity < (size_t)need) return QN_ERR_CAPACITY;
    }
    memset(im, 0, sizeof *im);
    im->width = d->width;
    im->height = d->height;
    im->cw = qn_cw(d->width, f->sampling);
    im->ch = qn_ch(d->height, f->sampling);
    im->fmt = *f;
    for (i = 0; i < np; ++i) {
        im->plane[i] = d->planes[i].data;
        im->stride[i] = d->planes[i].stride;
    }
    return QN_OK;
}

static uint8_t *qn_at(const qn_img *im, int ch, uint32_t x, uint32_t y)
{
    const qn_fmt *f = &im->fmt;
    static uint8_t qn_dummy;
    if (f->model == QN_MODEL_RGB) {
        if (f->layout == 0u) {
            uint32_t bpp = f->channels;
            uint8_t *row = im->plane[0] + (size_t)y * im->stride[0] + (size_t)x * bpp;
            int i;
            for (i = 0; i < f->channels; ++i)
                if (f->perm[i] == ch) return row + i;
            return &qn_dummy;
        }
        {
            int i;
            for (i = 0; i < f->channels; ++i)
                if (f->perm[i] == ch)
                    return im->plane[i] + (size_t)y * im->stride[i] + x;
            return &qn_dummy;
        }
    }
    switch (ch) {
    case 0:
        if (f->layout == 0u) {
            if (f->sampling == 0u) {
                uint32_t bpp = f->alpha ? 4u : 3u;
                return im->plane[0] + (size_t)y * im->stride[0] + (size_t)x * bpp
                       + (f->alpha ? 1u : 0u);
            }
            if (f->sampling == 1u) {
                static const uint8_t yy[4][2] = {{0, 2}, {1, 3}, {0, 2}, {1, 3}};
                return im->plane[0] + (size_t)y * im->stride[0] + (size_t)(x >> 1) * 4u
                       + yy[f->order][x & 1u];
            }
            return im->plane[0] + (size_t)(y >> 1) * im->stride[0] + (size_t)(x >> 1) * 6u
                   + (size_t)((y & 1u) * 2u + (x & 1u));
        }
        return im->plane[0] + (size_t)y * im->stride[0] + x;
    case 1:
    case 2: {
        int isv = (ch == 2);
        if (f->layout == 1u) {
            uint32_t pos = f->order == 0u ? (isv ? 1u : 0u) : (isv ? 0u : 1u);
            return im->plane[1] + (size_t)y * im->stride[1] + (size_t)x * 2u + pos;
        }
        if (f->layout == 2u) {
            uint32_t pi = f->order == 0u ? (isv ? 2u : 1u) : (isv ? 1u : 2u);
            return im->plane[pi] + (size_t)y * im->stride[pi] + x;
        }
        if (f->sampling == 0u) {
            uint32_t pos;
            if (f->alpha)
                pos = 2u + (f->order == 0u ? (isv ? 1u : 0u) : (isv ? 0u : 1u));
            else
                pos = 1u + (f->order == 0u ? (isv ? 1u : 0u) : (isv ? 0u : 1u));
            return im->plane[0] + (size_t)y * im->stride[0]
                   + (size_t)x * (f->alpha ? 4u : 3u) + pos;
        }
        if (f->sampling == 1u) {
            static const uint8_t uvp[4][2] = {{1, 3}, {0, 2}, {3, 1}, {2, 0}};
            return im->plane[0] + (size_t)y * im->stride[0] + (size_t)x * 4u
                   + uvp[f->order][isv ? 1 : 0];
        }
        {
            uint32_t pos = f->order == 0u ? (isv ? 5u : 4u) : (isv ? 4u : 5u);
            return im->plane[0] + (size_t)y * im->stride[0] + (size_t)x * 6u + pos;
        }
    }
    default:
        if (f->layout == 0u) {
            if (f->sampling == 0u && f->alpha)
                return im->plane[0] + (size_t)y * im->stride[0] + (size_t)x * 4u;
            return &qn_dummy;
        }
        if (f->layout == 1u) {
            if (f->alpha) return im->plane[2] + (size_t)y * im->stride[2] + x;
            return &qn_dummy;
        }
        if (f->alpha) return im->plane[3] + (size_t)y * im->stride[3] + x;
        return &qn_dummy;
    }
}

static uint8_t qn_get(const qn_img *im, int ch, uint32_t x, uint32_t y)
{
    return *qn_at(im, ch, x, y);
}

static void qn_put(const qn_img *im, int ch, uint32_t x, uint32_t y, uint8_t v)
{
    *qn_at(im, ch, x, y) = v;
}

static uint8_t qn_stream_get(const qn_img *im, const qn_cfg *c, int stream,
                             uint32_t x, uint32_t y)
{
    if (c->model == QN_MODEL_RGB) {
        if (c->opt.rgb_transform) {
            if (stream == 0) return qn_get(im, 1, x, y);
            if (stream == 1) return (uint8_t)(qn_get(im, 0, x, y) - qn_get(im, 1, x, y));
            if (stream == 2) return (uint8_t)(qn_get(im, 2, x, y) - qn_get(im, 1, x, y));
            return qn_get(im, 3, x, y);
        }
        return qn_get(im, stream, x, y);
    }
    return qn_get(im, stream, x, y);
}

static uint32_t qn_min_u32(uint32_t a, uint32_t b)
{
    return a < b ? a : b;
}

static int qn_block_add(qn_block *blks, int n, int stream, int kind, int slot,
                        int lower, uint32_t x, uint32_t y, uint32_t len)
{
    if (len == 0) return n;
    blks[n].stream = (uint8_t)stream;
    blks[n].kind = (uint8_t)kind;
    blks[n].slot = (uint8_t)slot;
    blks[n].lower = (uint8_t)lower;
    blks[n].len = (uint8_t)len;
    blks[n].x = x;
    blks[n].y = y;
    return n + 1;
}

static int qn_group_blocks(const qn_cfg *c, uint32_t gx, uint32_t gy, qn_block *blks)
{
    uint32_t w = c->width, h = c->height;
    int n = 0;
    if (c->model == QN_MODEL_RGB) {
        uint32_t x0 = gx * 16u;
        uint32_t len = qn_min_u32(16u, w - x0);
        int s;
        for (s = 0; s < 3; ++s) n = qn_block_add(blks, n, s, 0, 0, 0, x0, gy, len);
        if (c->alpha) n = qn_block_add(blks, n, 3, 0, 0, 0, x0, gy, len);
        return n;
    }
    if (c->sampling == 0u) {
        uint32_t x0 = gx * 16u;
        uint32_t len = qn_min_u32(16u, w - x0);
        n = qn_block_add(blks, n, 0, 0, 0, 0, x0, gy, len);
        n = qn_block_add(blks, n, 1, 1, 0, 0, x0, gy, len);
        n = qn_block_add(blks, n, 2, 1, 0, 0, x0, gy, len);
        if (c->alpha) n = qn_block_add(blks, n, 3, 0, 0, 0, x0, gy, len);
        return n;
    }
    if (c->sampling == 1u) {
        uint32_t x0 = gx * 32u;
        uint32_t l0 = qn_min_u32(16u, w - x0);
        uint32_t x1 = x0 + 16u;
        uint32_t l1 = x1 < w ? qn_min_u32(16u, w - x1) : 0u;
        uint32_t cx = gx * 16u;
        uint32_t lc = cx < c->cw ? qn_min_u32(16u, c->cw - cx) : 0u;
        n = qn_block_add(blks, n, 0, 0, 0, 0, x0, gy, l0);
        n = qn_block_add(blks, n, 0, 0, 0, 0, x1, gy, l1);
        n = qn_block_add(blks, n, 1, 1, 0, 0, cx, gy, lc);
        n = qn_block_add(blks, n, 2, 1, 0, 0, cx, gy, lc);
        if (c->alpha) {
            n = qn_block_add(blks, n, 3, 0, 0, 0, x0, gy, l0);
            n = qn_block_add(blks, n, 3, 0, 0, 0, x1, gy, l1);
        }
        return n;
    }
    {
        uint32_t x0 = gx * 32u;
        uint32_t y0 = gy * 2u;
        uint32_t l0 = qn_min_u32(16u, w - x0);
        uint32_t x1 = x0 + 16u;
        uint32_t l1 = x1 < w ? qn_min_u32(16u, w - x1) : 0u;
        uint32_t cx = gx * 16u;
        uint32_t lc = cx < c->cw ? qn_min_u32(16u, c->cw - cx) : 0u;
        int lower = (y0 + 1u < h);
        n = qn_block_add(blks, n, 0, 0, 0, 0, x0, y0, l0);
        n = qn_block_add(blks, n, 0, 0, 0, 0, x1, y0, l1);
        if (lower) {
            n = qn_block_add(blks, n, 0, 0, 1, 1, x0, y0 + 1u, l0);
            n = qn_block_add(blks, n, 0, 0, 1, 1, x1, y0 + 1u, l1);
        }
        n = qn_block_add(blks, n, 1, 1, 0, 0, cx, gy, lc);
        n = qn_block_add(blks, n, 2, 1, 0, 0, cx, gy, lc);
        if (c->alpha) {
            n = qn_block_add(blks, n, 3, 0, 0, 0, x0, y0, l0);
            n = qn_block_add(blks, n, 3, 0, 0, 0, x1, y0, l1);
            if (lower) {
                n = qn_block_add(blks, n, 3, 0, 1, 0, x0, y0 + 1u, l0);
                n = qn_block_add(blks, n, 3, 0, 1, 0, x1, y0 + 1u, l1);
            }
        }
        return n;
    }
}

/* 2D 预测器：缺少 UL 时按规则回退 LEFT；行首 L 为 0。 */
static int qn_predict_sample(int pred, int has_ul, int L, int U, int UL)
{
    switch (pred) {
    case QN_PRED_LEFT:
        return L;
    case QN_PRED_UP:
        return U;
    case QN_PRED_UP_LEFT:
        return has_ul ? UL : L;
    case QN_PRED_GRADIENT:
        return has_ul ? L + U - UL : L;
    case QN_PRED_AVERAGE:
        return (L + U) >> 1;
    case QN_PRED_PAETH: {
        int g, dl, du, dul;
        if (!has_ul) return L;
        g = L + U - UL;
        dl = g - L; if (dl < 0) dl = -dl;
        du = g - U; if (du < 0) du = -du;
        dul = g - UL; if (dul < 0) dul = -dul;
        if (dl <= du && dl <= dul) return L;
        if (du <= dul) return U;
        return UL;
    }
    default:
        return L;
    }
}

static uint32_t qn_hash_slot(const uint8_t *b)
{
    uint64_t h = 1469598103934665603ULL;
    int i;
    for (i = 0; i < 16; ++i) {
        h ^= b[i];
        h *= 1099511628211ULL;
    }
    h ^= h >> 32;
    return (uint32_t)(h & 63u);
}

/* ---- SWAR 解码辅助（64 位字内按字节独立运算） ---- */

static uint64_t qn_badd64(uint64_t a, uint64_t b)
{
    return ((a & 0x7F7F7F7F7F7F7F7FULL) + (b & 0x7F7F7F7F7F7F7F7FULL))
           ^ ((a ^ b) & 0x8080808080808080ULL);
}

static uint64_t qn_bcast(uint8_t v)
{
    return 0x0101010101010101ULL * (uint64_t)v;
}

static uint64_t qn_prefix8(uint64_t x)
{
    /* 逐字节无进位加法：每阶段把已有前缀加到相隔 1/2/4 字节的位置。 */
    x = qn_badd64(x, x << 8);
    x = qn_badd64(x, x << 16);
    x = qn_badd64(x, x << 32);
    return x;
}

/* 32 位输入中的 8 个 4 bit 半字节，按从低到高展开为 8 个字节。 */
static uint64_t qn_unpack_nibbles(uint32_t x)
{
    uint64_t v = (uint64_t)(x & 0xFFFFu) | ((uint64_t)(x >> 16) << 32);
    v = (v & 0x000000FF000000FFULL) | ((v & 0x0000FF000000FF00ULL) << 8);
    v = (v & 0x000F000F000F000FULL) | ((v & 0x00F000F000F000F0ULL) << 4);
    return v;
}

static uint64_t qn_signext4(uint64_t v)
{
    return v | ((v & 0x0808080808080808ULL) * 0x1EULL);
}

/* 一个字节的 4 个 2 bit 补码残差展开并符号扩展为 4 个字节。 */
static uint32_t qn_unpack2(uint8_t x)
{
    uint32_t v = (uint32_t)(x & 0x03u)
                 | ((uint32_t)(x & 0x0Cu) << 2)
                 | ((uint32_t)(x & 0x30u) << 4)
                 | ((uint32_t)(x & 0xC0u) << 6);
    uint32_t w = (v & 0xFFu) | ((v >> 8) << 16);
    w = (w & 0x000F000Fu) | ((w & 0x00F000F0u) << 4);
    return w | ((w & 0x02020202u) * 0x7Eu);
}

static void qn_store64(uint8_t *out, uint64_t v)
{
    int i;
    for (i = 0; i < 8; ++i) out[i] = (uint8_t)(v >> (8 * i));
}

static uint32_t qn_load32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
           | ((uint32_t)p[3] << 24);
}

static void qn_swar_diff4(const uint8_t payload[8], uint8_t left, uint8_t out[16])
{
    uint64_t w1 = qn_signext4(qn_unpack_nibbles(qn_load32(payload)));
    uint64_t w2 = qn_signext4(qn_unpack_nibbles(qn_load32(payload + 4)));
    w1 = qn_badd64(qn_prefix8(w1), qn_bcast(left));
    w2 = qn_badd64(qn_prefix8(w2), qn_bcast((uint8_t)((w1 >> 56) & 0xFFu)));
    qn_store64(out, w1);
    qn_store64(out + 8, w2);
}

static void qn_swar_diff2(const uint8_t payload[4], uint8_t left, uint8_t out[16])
{
    uint64_t w1 = (uint64_t)qn_unpack2(payload[0]) | ((uint64_t)qn_unpack2(payload[1]) << 32);
    uint64_t w2 = (uint64_t)qn_unpack2(payload[2]) | ((uint64_t)qn_unpack2(payload[3]) << 32);
    w1 = qn_badd64(qn_prefix8(w1), qn_bcast(left));
    w2 = qn_badd64(qn_prefix8(w2), qn_bcast((uint8_t)((w1 >> 56) & 0xFFu)));
    qn_store64(out, w1);
    qn_store64(out + 8, w2);
}

typedef struct qn_state {
    uint8_t left[4][2];
    uint8_t dict[64][16];
    uint8_t dict_valid[64];
    uint8_t fifo_ptr;
    uint8_t upper_last;
    uint32_t raw_run;
    uint32_t skip_left;
    uint32_t skip_level;
} qn_state;

static void qn_state_reset(qn_state *s)
{
    memset(s, 0, sizeof *s);
}

static int qn_dict_lookup(const qn_cfg *c, const qn_state *s, const uint8_t *block,
                          uint32_t *slot_out)
{
    uint32_t slot;
    if (c->opt.dict == QN_DICT_NONE) return 0;
    if (c->opt.dict == QN_DICT_DIRECT) {
        slot = qn_hash_slot(block);
        if (s->dict_valid[slot] && memcmp(s->dict[slot], block, 16) == 0) {
            *slot_out = slot;
            return 1;
        }
        return 0;
    }
    for (slot = 0; slot < 64u; ++slot)
        if (s->dict_valid[slot] && memcmp(s->dict[slot], block, 16) == 0) {
            *slot_out = slot;
            return 1;
        }
    return 0;
}

static void qn_dict_write(const qn_cfg *c, qn_state *s, const uint8_t *block)
{
    if (c->opt.dict == QN_DICT_NONE) return;
    if (c->opt.dict == QN_DICT_DIRECT) {
        uint32_t slot = qn_hash_slot(block);
        memcpy(s->dict[slot], block, 16);
        s->dict_valid[slot] = 1;
    } else {
        memcpy(s->dict[s->fifo_ptr], block, 16);
        s->dict_valid[s->fifo_ptr] = 1;
        s->fifo_ptr = (uint8_t)((s->fifo_ptr + 1u) & 63u);
    }
}

typedef struct qn_reader {
    const uint8_t *p;
    const uint8_t *end;
    int err;
    uint8_t tag_group;
    uint8_t batch_n;
    uint8_t batch_pos;
    uint8_t tags[32];
    uint32_t tags_read;
} qn_reader;

static void qn_rd_init(qn_reader *r, const uint8_t *p, size_t n, uint8_t tag_group)
{
    r->p = p;
    r->end = p + n;
    r->err = QN_OK;
    r->tag_group = tag_group;
    r->batch_n = 0;
    r->batch_pos = 0;
    r->tags_read = 0;
}

static int qn_rd_tag(qn_reader *r, uint8_t *tag)
{
    if (r->err) return r->err;
    if (r->tag_group == 0u) {
        if (r->p >= r->end) { r->err = QN_ERR_TRUNCATED; return r->err; }
        *tag = *r->p++;
        r->tags_read++;
        return QN_OK;
    }
    if (r->batch_pos < r->batch_n) {
        *tag = r->tags[r->batch_pos++];
        r->tags_read++;
        return QN_OK;
    }
    {
        uint8_t n;
        if (r->p >= r->end) { r->err = QN_ERR_TRUNCATED; return r->err; }
        n = *r->p++;
        if (n == 0u || n > r->tag_group) { r->err = QN_ERR_CORRUPT; return r->err; }
        if ((size_t)(r->end - r->p) < (size_t)n) { r->err = QN_ERR_TRUNCATED; return r->err; }
        memcpy(r->tags, r->p, n);
        r->p += n;
        r->batch_n = n;
        r->batch_pos = 1;
        *tag = r->tags[0];
        r->tags_read++;
        return QN_OK;
    }
}

static int qn_rd_bytes(qn_reader *r, uint8_t *dst, size_t n)
{
    if (r->err) return r->err;
    if ((size_t)(r->end - r->p) < n) { r->err = QN_ERR_TRUNCATED; return r->err; }
    if (n != 0) memcpy(dst, r->p, n);
    r->p += n;
    return QN_OK;
}

static int qn_rd_batch_clean(const qn_reader *r)
{
    if (r->tag_group != 0u && r->batch_pos != r->batch_n) return 0;
    return 1;
}

typedef struct qn_dec {
    const qn_cfg *c;
    qn_img *im;
    qn_state st;
    qn_reader rd;
} qn_dec;

typedef struct qn_gctx {
    uint32_t gx, gy;
    uint8_t upper[32];
    uint8_t upper_last;
} qn_gctx;

static int qn_mod256(int v)
{
    int r = v % 256;
    if (r < 0) r += 256;
    return r;
}

static int qn_res_byte4(uint8_t nib)
{
    return (int)((nib ^ 8u) - 8u);
}

static int qn_res_byte2(uint8_t b)
{
    return (int)((b ^ 2u) - 2u);
}

static void qn_dec_reconstruct(const qn_dec *d, const qn_block *b, const uint8_t *payload,
                               int bits, uint8_t vals[16], const qn_gctx *g)
{
    const qn_cfg *c = d->c;
    int i;
    int res[16];
    uint8_t L = d->st.left[b->stream][b->slot];
    int plain = 1;
    if (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420 && b->lower &&
        c->opt.pred420 != QN_PRED_LEFT)
        plain = 0;
    if (bits == 2) {
        for (i = 0; i < 16; ++i) res[i] = qn_res_byte2((uint8_t)((payload[i >> 2] >> (2 * (i & 3))) & 3u));
    } else {
        for (i = 0; i < 16; ++i) res[i] = qn_res_byte4((uint8_t)((payload[i >> 1] >> (4 * (i & 1))) & 15u));
    }
    if (plain && c->opt.swar) {
        if (bits == 2) qn_swar_diff2(payload, L, vals);
        else qn_swar_diff4(payload, L, vals);
        return;
    }
    if (plain) {
        int P = L;
        for (i = 0; i < 16; ++i) {
            P = qn_mod256(P + res[i]);
            vals[i] = (uint8_t)P;
        }
    } else {
        for (i = 0; i < 16; ++i) {
            int j = (int)(b->x - g->gx * 32u) + i;
            int Ls = (i == 0) ? (int)L : (int)vals[i - 1];
            int U = g->upper[j];
            int has_ul = (g->gx != 0u || j != 0);
            int UL = j > 0 ? (int)g->upper[j - 1] : (int)d->st.upper_last;
            int P = qn_predict_sample(c->opt.pred420, has_ul, Ls, U, UL);
            vals[i] = (uint8_t)qn_mod256(P + res[i]);
        }
    }
}

static int qn_dec_block(qn_dec *d, qn_gctx *g, const qn_block *b, uint8_t vals[16],
                        int have_tag, uint8_t first_tag)
{
    const qn_cfg *c = d->c;
    qn_state *s = &d->st;
    int err;
    uint8_t tag = 0;
    int stream = b->stream;
    int i;
    memset(vals, 0, 16);
    if (b->len < 16u) {
        if (c->opt.tag_group != 0u) {
            if (have_tag) tag = first_tag;
            else { err = qn_rd_tag(&d->rd, &tag); if (err) return err; }
            if (tag != QN_TAG_TAIL) return QN_ERR_CORRUPT;
        }
        err = qn_rd_bytes(&d->rd, vals, b->len);
        if (err) return err;
        s->left[stream][b->slot] = vals[b->len - 1];
    } else {
        if (have_tag) tag = first_tag;
        else { err = qn_rd_tag(&d->rd, &tag); if (err) return err; }
        if (tag == QN_TAG_RUN) {
            uint8_t L = s->left[stream][b->slot];
            memset(vals, L, 16);
            s->left[stream][b->slot] = L;
        } else if (tag >= QN_TAG_INDEX && tag < QN_TAG_INDEX + 64) {
            uint32_t slot = (uint32_t)(tag - QN_TAG_INDEX);
            if (!s->dict_valid[slot]) return QN_ERR_INDEX;
            memcpy(vals, s->dict[slot], 16);
            s->left[stream][b->slot] = vals[15];
        } else if (tag == QN_TAG_DIFF2 || tag == QN_TAG_DIFF4) {
            uint8_t payload[8];
            int n = tag == QN_TAG_DIFF2 ? 4 : 8;
            if (tag == QN_TAG_DIFF2 && !c->opt.diff2) return QN_ERR_CORRUPT;
            err = qn_rd_bytes(&d->rd, payload, (size_t)n);
            if (err) return err;
            qn_dec_reconstruct(d, b, payload, n == 4 ? 2 : 4, vals, g);
            s->left[stream][b->slot] = vals[15];
            qn_dict_write(c, s, vals);
        } else if (tag == QN_TAG_RAW) {
            err = qn_rd_bytes(&d->rd, vals, 16);
            if (err) return err;
            s->left[stream][b->slot] = vals[15];
            qn_dict_write(c, s, vals);
        } else {
            return QN_ERR_CORRUPT;
        }
    }
    if (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420 && stream == 0 &&
        b->kind == 0u && b->lower == 0u) {
        uint32_t off = b->x - g->gx * 32u;
        for (i = 0; i < (int)b->len; ++i) g->upper[off + (uint32_t)i] = vals[i];
        g->upper_last = vals[b->len - 1];
    }
    return QN_OK;
}

static void qn_scatter_group(qn_img *im, const qn_cfg *c, const qn_block *blks, int nb,
                             uint8_t vals[QN_MAX_BLOCKS][16])
{
    int bi, i;
    for (bi = 0; bi < nb; ++bi) {
        const qn_block *b = &blks[bi];
        if (c->model == QN_MODEL_RGB && c->opt.rgb_transform) {
            if (b->stream == 0) {
                for (i = 0; i < (int)b->len; ++i)
                    qn_put(im, 1, b->x + (uint32_t)i, b->y, vals[bi][i]);
            } else if (b->stream == 1) {
                for (i = 0; i < (int)b->len; ++i)
                    qn_put(im, 0, b->x + (uint32_t)i, b->y,
                           (uint8_t)(vals[0][i] + vals[bi][i]));
            } else if (b->stream == 2) {
                for (i = 0; i < (int)b->len; ++i)
                    qn_put(im, 2, b->x + (uint32_t)i, b->y,
                           (uint8_t)(vals[0][i] + vals[bi][i]));
            } else {
                for (i = 0; i < (int)b->len; ++i)
                    qn_put(im, 3, b->x + (uint32_t)i, b->y, vals[bi][i]);
            }
        } else {
            for (i = 0; i < (int)b->len; ++i)
                qn_put(im, b->stream, b->x + (uint32_t)i, b->y, vals[bi][i]);
        }
    }
}

static int qn_decode_group(qn_dec *d, uint32_t gx, uint32_t gy, int first_tag)
{
    qn_block blks[QN_MAX_BLOCKS];
    uint8_t vals[QN_MAX_BLOCKS][16];
    qn_gctx g;
    int nb = qn_group_blocks(d->c, gx, gy, blks);
    int bi;
    memset(&g, 0, sizeof g);
    g.gx = gx;
    g.gy = gy;
    for (bi = 0; bi < nb; ++bi) {
        int err;
        int have = (bi == 0 && first_tag >= 0);
        err = qn_dec_block(d, &g, &blks[bi], vals[bi], have,
                           have ? (uint8_t)first_tag : 0u);
        if (err) return err;
    }
    qn_scatter_group(d->im, d->c, blks, nb, vals);
    if (d->c->sampling == QN_SAMPLING_420) d->st.upper_last = g.upper_last;
    return QN_OK;
}

static void qn_copy_group(qn_img *im, const qn_cfg *c, uint32_t gx, uint32_t gy)
{
    uint32_t i, r;
    if (c->model == QN_MODEL_RGB || c->sampling == 0u) {
        int nch = 3 + (int)c->alpha;
        uint32_t x0 = gx * 16u;
        for (i = 0; i < 16u; ++i) {
            int ch;
            for (ch = 0; ch < nch; ++ch)
                qn_put(im, ch, x0 + i, gy, qn_get(im, ch, x0 - 16u + i, gy));
        }
    } else if (c->sampling == 1u) {
        uint32_t x0 = gx * 32u;
        uint32_t cx = gx * 16u;
        for (i = 0; i < 32u; ++i) {
            qn_put(im, 0, x0 + i, gy, qn_get(im, 0, x0 - 32u + i, gy));
            if (c->alpha) qn_put(im, 3, x0 + i, gy, qn_get(im, 3, x0 - 32u + i, gy));
        }
        for (i = 0; i < 16u; ++i) {
            qn_put(im, 1, cx + i, gy, qn_get(im, 1, cx - 16u + i, gy));
            qn_put(im, 2, cx + i, gy, qn_get(im, 2, cx - 16u + i, gy));
        }
    } else {
        uint32_t x0 = gx * 32u;
        uint32_t cx = gx * 16u;
        for (r = 0; r < 2u; ++r) {
            uint32_t y = gy * 2u + r;
            for (i = 0; i < 32u; ++i) {
                qn_put(im, 0, x0 + i, y, qn_get(im, 0, x0 - 32u + i, y));
                if (c->alpha) qn_put(im, 3, x0 + i, y, qn_get(im, 3, x0 - 32u + i, y));
            }
        }
        for (i = 0; i < 16u; ++i) {
            qn_put(im, 1, cx + i, gy, qn_get(im, 1, cx - 16u + i, gy));
            qn_put(im, 2, cx + i, gy, qn_get(im, 2, cx - 16u + i, gy));
        }
    }
}

static int qn_lm_complete(const qn_cfg *c, uint32_t gx, uint32_t gy)
{
    if (gx + 1u >= c->groups_x) return 0;
    if (c->sampling == 2u && gy * 2u + 1u >= c->height) return 0;
    return 1;
}

static uint32_t qn_lm_max(const qn_cfg *c, uint32_t gx, uint32_t gy)
{
    uint32_t m;
    if (gx == 0u || !qn_lm_complete(c, gx, gy)) return 0u;
    m = c->groups_x - 1u - gx;
    if (m > 255u) m = 255u;
    return m;
}

static int qn_decode_one_slice(qn_dec *d, uint32_t start, uint32_t end)
{
    const qn_cfg *c = d->c;
    uint32_t gy, gy_end;
    qn_state_reset(&d->st);
    gy = (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420) ? start / 2u : start;
    gy_end = (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420)
                 ? (end + 1u) / 2u : end;
    for (; gy < gy_end; ++gy) {
        uint32_t gx = 0;
        memset(d->st.left, 0, sizeof d->st.left);
        d->st.upper_last = 0;
        while (gx < c->groups_x) {
            if (c->opt.long_match && qn_lm_max(c, gx, gy) != 0u) {
                uint8_t tag;
                int err = qn_rd_tag(&d->rd, &tag);
                if (err) return err;
                if (tag == QN_TAG_LM) {
                    uint8_t count;
                    uint32_t k;
                    err = qn_rd_bytes(&d->rd, &count, 1);
                    if (err) return err;
                    if (count == 0u || count > qn_lm_max(c, gx, gy)) return QN_ERR_CORRUPT;
                    for (k = 0; k < count; ++k) qn_copy_group(d->im, c, gx + k, gy);
                    gx += count;
                    continue;
                }
                err = qn_decode_group(d, gx, gy, (int)tag);
                if (err) return err;
            } else {
                int err = qn_decode_group(d, gx, gy, -1);
                if (err) return err;
            }
            ++gx;
        }
    }
    if (d->rd.err) return d->rd.err;
    if (!qn_rd_batch_clean(&d->rd)) return QN_ERR_CORRUPT;
    return QN_OK;
}

typedef struct qn_hdr {
    uint32_t width, height;
    uint32_t total_tags;
    uint8_t model, sampling, alpha, slice_rows;
    qn_options opt;
} qn_hdr;

static uint32_t qn_rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
           | ((uint32_t)p[3] << 24);
}

static void qn_put32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t qn_flags_from_options(const qn_options *o)
{
    uint32_t f = 0;
    uint32_t tg = o->tag_group == 16u ? 1u : (o->tag_group == 32u ? 2u : 0u);
    f |= (uint32_t)(o->dict & 3u);
    f |= (uint32_t)(o->diff2 ? 1u : 0u) << 2;
    f |= (uint32_t)(o->rgb_transform ? 1u : 0u) << 3;
    f |= (uint32_t)(o->pred420 & 7u) << 4;
    f |= (uint32_t)(o->long_match ? 1u : 0u) << 7;
    f |= tg << 8;
    return f;
}

static uint32_t qn_slice_count_h(uint32_t height, uint32_t slice_rows)
{
    if (slice_rows == 0u) return 1u;
    return (uint32_t)(((uint64_t)height + slice_rows - 1u) / slice_rows);
}

static void qn_slice_range(const qn_hdr *h, uint32_t idx, uint32_t *start, uint32_t *end)
{
    if (h->slice_rows == 0u) {
        *start = 0u;
        *end = h->height;
        return;
    }
    *start = (uint32_t)((uint64_t)idx * h->slice_rows);
    *end = *start + h->slice_rows;
    if (*end > h->height) *end = h->height;
}

static int qn_parse_header(const uint8_t *src, size_t n, qn_hdr *h)
{
    uint32_t flags, code;
    int e;
    if (!src || !h) return QN_ERR_ARGUMENT;
    if (n < QN_HEADER_SIZE) return QN_ERR_TRUNCATED;
    if (src[0] != 'Q' || src[1] != 'N' || src[2] != 'X' || src[3] != 'T')
        return QN_ERR_MAGIC;
    if (src[4] != QN_VERSION) return QN_ERR_VERSION;
    memset(h, 0, sizeof *h);
    h->model = src[5];
    h->sampling = src[6];
    h->alpha = src[7];
    if (h->model > 1u || h->sampling > 2u || h->alpha > 1u) return QN_ERR_CORRUPT;
    if (h->model == QN_MODEL_RGB && h->sampling != 0u) return QN_ERR_CORRUPT;
    h->width = qn_rd32le(src + 8);
    h->height = qn_rd32le(src + 12);
    if (h->width == 0u || h->height == 0u || h->width > QN_MAX_DIM ||
        h->height > QN_MAX_DIM)
        return QN_ERR_DIMENSION;
    flags = qn_rd32le(src + 16);
    if ((flags & ~QN_FLAG_MASK) != 0u) return QN_ERR_CORRUPT;
    h->slice_rows = src[20];
    if (src[21] != 0u || src[22] != 0u || src[23] != 0u) return QN_ERR_CORRUPT;
    h->total_tags = qn_rd32le(src + 24);
    if (src[28] != 0u || src[29] != 0u || src[30] != 0u || src[31] != 0u)
        return QN_ERR_CORRUPT;
    h->opt.dict = (uint8_t)(flags & 3u);
    h->opt.diff2 = (uint8_t)((flags >> 2) & 1u);
    h->opt.rgb_transform = (uint8_t)((flags >> 3) & 1u);
    h->opt.pred420 = (uint8_t)((flags >> 4) & 7u);
    h->opt.long_match = (uint8_t)((flags >> 7) & 1u);
    code = (flags >> 8) & 3u;
    if (code == 3u) return QN_ERR_CORRUPT;
    h->opt.tag_group = (uint8_t)(code == 1u ? 16u : (code == 2u ? 32u : 0u));
    h->opt.raw_skip = 0u;
    h->opt.swar = 0u;
    h->opt.slice_rows = h->slice_rows;
    e = qn_validate_options(&h->opt, h->model, h->sampling);
    if (e != QN_OK) return QN_ERR_CORRUPT;
    return QN_OK;
}

static int qn_parse_directory(const uint8_t *src, size_t src_size, const qn_hdr *h,
                              uint32_t *count_out, uint64_t *payload_off)
{
    uint32_t c = qn_slice_count_h(h->height, h->slice_rows);
    uint64_t ds, prev_end;
    uint32_t i;
    *count_out = c;
    if (h->slice_rows == 0u) {
        *payload_off = QN_HEADER_SIZE;
        return QN_OK;
    }
    ds = 4u + (uint64_t)c * 8u;
    if ((uint64_t)src_size < (uint64_t)QN_HEADER_SIZE + ds) return QN_ERR_TRUNCATED;
    if (qn_rd32le(src + QN_HEADER_SIZE) != c) return QN_ERR_CORRUPT;
    *payload_off = (uint64_t)QN_HEADER_SIZE + ds;
    prev_end = *payload_off;
    for (i = 0; i < c; ++i) {
        const uint8_t *ent = src + QN_HEADER_SIZE + 4u + (uint64_t)i * 8u;
        uint32_t off = qn_rd32le(ent);
        uint32_t len = qn_rd32le(ent + 4);
        if ((uint64_t)off != prev_end) return QN_ERR_CORRUPT;
        if (off > src_size || (uint64_t)len > (uint64_t)src_size - off)
            return QN_ERR_TRUNCATED;
        prev_end = (uint64_t)off + len;
    }
    if (prev_end != (uint64_t)src_size)
        return prev_end < (uint64_t)src_size ? QN_ERR_TRAILING : QN_ERR_TRUNCATED;
    return QN_OK;
}

static void qn_dir_entry(const uint8_t *src, size_t src_size, const qn_hdr *h,
                         uint32_t idx, uint32_t *off, uint32_t *len)
{
    if (h->slice_rows == 0u) {
        *off = QN_HEADER_SIZE;
        *len = (uint32_t)(src_size - QN_HEADER_SIZE);
    } else {
        const uint8_t *ent = src + QN_HEADER_SIZE + 4u + (uint64_t)idx * 8u;
        *off = qn_rd32le(ent);
        *len = qn_rd32le(ent + 4);
    }
}

static int qn_prepare_decode(const uint8_t *src, size_t src_size, qn_desc *dst,
                             qn_hdr *h, qn_cfg *cfg, qn_img *img)
{
    qn_fmt f;
    int e;
    if (!dst) return QN_ERR_ARGUMENT;
    e = qn_parse_header(src, src_size, h);
    if (e != QN_OK) return e;
    if (dst->width == 0u && dst->height == 0u) {
        dst->width = h->width;
        dst->height = h->height;
    } else if (dst->width != h->width || dst->height != h->height) {
        return QN_ERR_DIMENSION;
    }
    e = qn_bind_desc(dst, img, &f);
    if (e != QN_OK) return e;
    if (f.model != h->model || f.sampling != h->sampling || f.alpha != h->alpha)
        return QN_ERR_FORMAT;
    qn_cfg_set(cfg, h->model, h->sampling, h->alpha, h->width, h->height, &h->opt);
    cfg->opt.swar = dst->options.swar != 0u ? 1u : 0u;
    cfg->opt.raw_skip = 0u;
    return QN_OK;
}

int qn_decode_info(const uint8_t *src, size_t src_size, qn_info *info)
{
    qn_hdr h;
    int e;
    if (!info) return QN_ERR_ARGUMENT;
    e = qn_parse_header(src, src_size, &h);
    if (e != QN_OK) return e;
    memset(info, 0, sizeof *info);
    info->width = h.width;
    info->height = h.height;
    info->model = h.model;
    info->sampling = h.sampling;
    info->alpha = h.alpha;
    info->options = h.opt;
    return QN_OK;
}

int qn_decode(const uint8_t *src, size_t src_size, qn_desc *dst, size_t *consumed)
{
    qn_hdr h;
    qn_cfg cfg;
    qn_img img;
    qn_dec d;
    uint32_t sc, i;
    uint64_t payload_off;
    int e;
    if (consumed) *consumed = 0;
    if (!src || !dst) return QN_ERR_ARGUMENT;
    e = qn_prepare_decode(src, src_size, dst, &h, &cfg, &img);
    if (e != QN_OK) return e;
    e = qn_parse_directory(src, src_size, &h, &sc, &payload_off);
    if (e != QN_OK) return e;
    memset(&d, 0, sizeof d);
    d.c = &cfg;
    d.im = &img;
    qn_rd_init(&d.rd, src + (size_t)payload_off,
               src_size - (size_t)payload_off, cfg.opt.tag_group);
    for (i = 0; i < sc; ++i) {
        uint32_t start, end, off, len;
        qn_slice_range(&h, i, &start, &end);
        qn_dir_entry(src, src_size, &h, i, &off, &len);
        e = qn_decode_one_slice(&d, start, end);
        if (e != QN_OK) return e;
        if (h.slice_rows != 0u && d.rd.p != src + (size_t)off + (size_t)len)
            return QN_ERR_CORRUPT;
    }
    if (d.rd.err) return d.rd.err;
    if (d.rd.tags_read != h.total_tags) return QN_ERR_CORRUPT;
    if (d.rd.p != src + src_size) return QN_ERR_TRAILING;
    if (consumed) *consumed = src_size;
    return QN_OK;
}

int qn_decode_slice(const uint8_t *src, size_t src_size, uint32_t slice_index, qn_desc *dst)
{
    qn_hdr h;
    qn_cfg cfg;
    qn_img img;
    qn_dec d;
    uint32_t sc, start, end, off, len;
    uint64_t payload_off;
    int e;
    if (!src || !dst) return QN_ERR_ARGUMENT;
    e = qn_prepare_decode(src, src_size, dst, &h, &cfg, &img);
    if (e != QN_OK) return e;
    e = qn_parse_directory(src, src_size, &h, &sc, &payload_off);
    if (e != QN_OK) return e;
    if (slice_index >= sc) return QN_ERR_ARGUMENT;
    qn_slice_range(&h, slice_index, &start, &end);
    qn_dir_entry(src, src_size, &h, slice_index, &off, &len);
    memset(&d, 0, sizeof d);
    d.c = &cfg;
    d.im = &img;
    qn_rd_init(&d.rd, src + off, (size_t)len, cfg.opt.tag_group);
    e = qn_decode_one_slice(&d, start, end);
    if (e != QN_OK) return e;
    if (d.rd.err) return d.rd.err;
    if (d.rd.p != src + off + len) return QN_ERR_CORRUPT;
    return QN_OK;
}

typedef struct qn_batch_item {
    uint8_t tag;
    uint8_t len;
    uint8_t payload[16];
} qn_batch_item;

typedef struct qn_wr {
    uint8_t *dst;
    size_t cap;
    size_t pos;
    int err;
    uint32_t tag_count;
    uint8_t group_n;
    uint8_t batch_n;
    qn_batch_item batch[32];
} qn_wr;

static void qn_wr_put(qn_wr *w, const void *p, size_t n)
{
    if (w->err != QN_OK) return;
    if (n > w->cap - w->pos) { w->err = QN_ERR_CAPACITY; return; }
    if (n != 0) memcpy(w->dst + w->pos, p, n);
    w->pos += n;
}

static void qn_flush_batch(qn_wr *w)
{
    int i;
    uint8_t c;
    if (w->batch_n == 0u) return;
    c = w->batch_n;
    qn_wr_put(w, &c, 1u);
    for (i = 0; i < (int)w->batch_n; ++i) qn_wr_put(w, &w->batch[i].tag, 1u);
    for (i = 0; i < (int)w->batch_n; ++i)
        qn_wr_put(w, w->batch[i].payload, w->batch[i].len);
    w->batch_n = 0u;
}

static void qn_emit(qn_wr *w, uint8_t tag, const uint8_t *payload, uint8_t len)
{
    w->tag_count++;
    if (w->group_n == 0u) {
        qn_wr_put(w, &tag, 1u);
        qn_wr_put(w, payload, len);
        return;
    }
    w->batch[w->batch_n].tag = tag;
    w->batch[w->batch_n].len = len;
    if (len != 0u) memcpy(w->batch[w->batch_n].payload, payload, len);
    w->batch_n++;
    if (w->batch_n == w->group_n) qn_flush_batch(w);
}

typedef struct qn_enc {
    qn_wr wr;
    qn_cfg cfg;
    qn_img *im;
    qn_state st;
} qn_enc;

static void qn_extract_block(const qn_img *im, const qn_cfg *c, const qn_block *b,
                             uint8_t vals[16])
{
    int i;
    memset(vals, 0, 16);
    for (i = 0; i < (int)b->len; ++i)
        vals[i] = qn_stream_get(im, c, b->stream, b->x + (uint32_t)i, b->y);
}

static int qn_residual(int x, int p)
{
    int d = (x - p) % 256;
    if (d < 0) d += 256;
    if (d > 127) d -= 256;
    return d;
}

static void qn_enc_block(qn_enc *e, const qn_block *b, const uint8_t vals[16],
                         const qn_gctx *g)
{
    qn_cfg *c = &e->cfg;
    qn_state *s = &e->st;
    qn_wr *w = &e->wr;
    uint8_t *Lp = &s->left[b->stream][b->slot];
    int i;
    if (b->len < 16u) {
        if (c->opt.tag_group != 0u) qn_emit(w, QN_TAG_TAIL, vals, b->len);
        else qn_wr_put(w, vals, b->len);
        *Lp = vals[b->len - 1u];
        return;
    }
    if (c->opt.raw_skip != 0u && s->skip_left != 0u) {
        qn_emit(w, QN_TAG_RAW, vals, 16u);
        qn_dict_write(c, s, vals);
        *Lp = vals[15];
        s->skip_left--;
        return;
    }
    {
        int same = 1;
        uint32_t slot = 0;
        for (i = 0; i < 16; ++i)
            if (vals[i] != *Lp) { same = 0; break; }
        if (same) {
            qn_emit(w, QN_TAG_RUN, NULL, 0u);
            *Lp = vals[15];
            s->raw_run = 0u;
            s->skip_level = 0u;
            return;
        }
        if (qn_dict_lookup(c, s, vals, &slot)) {
            uint8_t tag = (uint8_t)(QN_TAG_INDEX + slot);
            qn_emit(w, tag, NULL, 0u);
            *Lp = vals[15];
            s->raw_run = 0u;
            s->skip_level = 0u;
            return;
        }
    }
    {
        int res[16];
        int can2 = 1, can4 = 1;
        int use_pred = 0;
        if (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420 && b->lower &&
            c->opt.pred420 != QN_PRED_LEFT)
            use_pred = 1;
        if (use_pred) {
            for (i = 0; i < 16; ++i) {
                int j = (int)(b->x - g->gx * 32u) + i;
                int Ls = (i == 0) ? (int)*Lp : (int)vals[i - 1];
                int U = g->upper[j];
                int has_ul = (g->gx != 0u || j != 0);
                int UL = j > 0 ? (int)g->upper[j - 1] : (int)s->upper_last;
                int pp = qn_predict_sample(c->opt.pred420, has_ul, Ls, U, UL);
                res[i] = qn_residual((int)vals[i], pp);
            }
        } else {
            int P = *Lp;
            for (i = 0; i < 16; ++i) {
                res[i] = qn_residual((int)vals[i], P);
                P = vals[i];
            }
        }
        for (i = 0; i < 16; ++i) {
            if (res[i] < -2 || res[i] > 1) can2 = 0;
            if (res[i] < -8 || res[i] > 7) can4 = 0;
        }
        if (can2 && c->opt.diff2) {
            uint8_t payload[4];
            memset(payload, 0, sizeof payload);
            for (i = 0; i < 16; ++i)
                payload[i >> 2] |= (uint8_t)(((uint32_t)res[i] & 3u) << (2 * (i & 3)));
            qn_emit(w, QN_TAG_DIFF2, payload, 4u);
            qn_dict_write(c, s, vals);
            *Lp = vals[15];
            s->raw_run = 0u;
            s->skip_level = 0u;
        } else if (can4) {
            uint8_t payload[8];
            memset(payload, 0, sizeof payload);
            for (i = 0; i < 16; ++i)
                payload[i >> 1] |= (uint8_t)(((uint32_t)res[i] & 15u) << (4 * (i & 1)));
            qn_emit(w, QN_TAG_DIFF4, payload, 8u);
            qn_dict_write(c, s, vals);
            *Lp = vals[15];
            s->raw_run = 0u;
            s->skip_level = 0u;
        } else {
            qn_emit(w, QN_TAG_RAW, vals, 16u);
            qn_dict_write(c, s, vals);
            *Lp = vals[15];
            if (c->opt.raw_skip != 0u) {
                s->raw_run++;
                if (s->raw_run >= c->opt.raw_skip) {
                    s->skip_left = 2u << s->skip_level;
                    if (s->skip_level < 2u) s->skip_level++;
                    s->raw_run = 0u;
                }
            }
        }
    }
}

static int qn_encode_slice(qn_enc *e, uint32_t start, uint32_t end)
{
    qn_cfg *c = &e->cfg;
    qn_wr *w = &e->wr;
    uint32_t gy, gy_end;
    int chroma420 = (c->model == QN_MODEL_YUV && c->sampling == QN_SAMPLING_420);
    gy = chroma420 ? start / 2u : start;
    gy_end = chroma420 ? (end + 1u) / 2u : end;
    qn_state_reset(&e->st);
    for (; gy < gy_end; ++gy) {
        uint8_t prev[QN_MAX_BLOCKS][16];
        int prev_nb = -1;
        uint32_t gx = 0;
        memset(e->st.left, 0, sizeof e->st.left);
        e->st.upper_last = 0u;
        while (gx < c->groups_x) {
            qn_block blks[QN_MAX_BLOCKS];
            uint8_t cur[QN_MAX_BLOCKS][16];
            qn_gctx g;
            int nb = qn_group_blocks(c, gx, gy, blks);
            int bi;
            memset(&g, 0, sizeof g);
            g.gx = gx;
            g.gy = gy;
            for (bi = 0; bi < nb; ++bi) qn_extract_block(e->im, c, &blks[bi], cur[bi]);
            if (chroma420) {
                uint32_t x0 = gx * 32u;
                uint32_t y0 = gy * 2u;
                uint32_t n = qn_min_u32(32u, c->width - x0);
                uint32_t j;
                for (j = 0; j < n; ++j)
                    g.upper[j] = qn_stream_get(e->im, c, 0, x0 + j, y0);
                g.upper_last = g.upper[n - 1u];
            }
            if (c->opt.long_match && qn_lm_max(c, gx, gy) != 0u && e->st.skip_left == 0u &&
                prev_nb == nb) {
                int same = 1;
                for (bi = 0; bi < nb && same; ++bi) {
                    if (blks[bi].len != 16u || memcmp(cur[bi], prev[bi], 16) != 0)
                        same = 0;
                }
                if (same) {
                    uint32_t count = 1u;
                    uint32_t mx = qn_lm_max(c, gx, gy);
                    while (count < mx) {
                        qn_block nb2[QN_MAX_BLOCKS];
                        uint8_t nv[QN_MAX_BLOCKS][16];
                        int nnb = qn_group_blocks(c, gx + count, gy, nb2);
                        int k, eq = (nnb == nb);
                        for (k = 0; k < nnb && eq; ++k) {
                            qn_extract_block(e->im, c, &nb2[k], nv[k]);
                            if (nb2[k].len != 16u || memcmp(nv[k], prev[k], 16) != 0)
                                eq = 0;
                        }
                        if (!eq) break;
                        count++;
                    }
                    {
                        uint8_t cnt = (uint8_t)count;
                        qn_emit(w, QN_TAG_LM, &cnt, 1u);
                    }
                    e->st.raw_run = 0u;
                    e->st.skip_level = 0u;
                    gx += count;
                    if (w->err != QN_OK) return w->err;
                    continue;
                }
            }
            for (bi = 0; bi < nb; ++bi) qn_enc_block(e, &blks[bi], cur[bi], &g);
            if (w->err != QN_OK) return w->err;
            if (c->sampling == QN_SAMPLING_420) e->st.upper_last = g.upper_last;
            memcpy(prev, cur, sizeof prev);
            prev_nb = nb;
            gx++;
        }
    }
    qn_flush_batch(w);
    return w->err;
}

int qn_encode(const qn_desc *src, uint8_t *dst, size_t dst_cap, size_t *out_size)
{
    qn_fmt f;
    qn_img img;
    qn_cfg cfg;
    qn_enc e;
    uint8_t hdr[QN_HEADER_SIZE];
    uint32_t sc, i;
    int err;
    if (out_size) *out_size = 0;
    if (!src || !dst) return QN_ERR_ARGUMENT;
    err = qn_bind_desc(src, &img, &f);
    if (err != QN_OK) return err;
    err = qn_validate_options(&src->options, f.model, f.sampling);
    if (err != QN_OK) return err;
    qn_cfg_set(&cfg, f.model, f.sampling, f.alpha, src->width, src->height, &src->options);
    memset(&e, 0, sizeof e);
    e.cfg = cfg;
    e.im = &img;
    e.wr.dst = dst;
    e.wr.cap = dst_cap;
    e.wr.err = QN_OK;
    e.wr.group_n = src->options.tag_group;
    memset(hdr, 0, sizeof hdr);
    hdr[0] = 'Q'; hdr[1] = 'N'; hdr[2] = 'X'; hdr[3] = 'T';
    hdr[4] = QN_VERSION;
    hdr[5] = f.model;
    hdr[6] = f.sampling;
    hdr[7] = f.alpha;
    qn_put32le(hdr + 8, src->width);
    qn_put32le(hdr + 12, src->height);
    qn_put32le(hdr + 16, qn_flags_from_options(&src->options));
    hdr[20] = src->options.slice_rows;
    qn_wr_put(&e.wr, hdr, QN_HEADER_SIZE);
    sc = qn_slice_count_h(src->height, src->options.slice_rows);
    if (src->options.slice_rows != 0u) {
        uint8_t zeros[8];
        uint8_t cnt[4];
        memset(zeros, 0, sizeof zeros);
        qn_put32le(cnt, sc);
        qn_wr_put(&e.wr, cnt, 4u);
        for (i = 0; i < sc; ++i) qn_wr_put(&e.wr, zeros, 8u);
    }
    if (e.wr.err != QN_OK) return e.wr.err;
    for (i = 0; i < sc; ++i) {
        uint32_t start, end;
        size_t s0 = e.wr.pos;
        if (src->options.slice_rows != 0u) {
            start = i * (uint32_t)src->options.slice_rows;
            end = start + src->options.slice_rows;
            if (end > src->height) end = src->height;
        } else {
            start = 0u;
            end = src->height;
        }
        err = qn_encode_slice(&e, start, end);
        if (err != QN_OK) return err;
        if (src->options.slice_rows != 0u) {
            size_t s1 = e.wr.pos;
            uint8_t *ent = dst + QN_HEADER_SIZE + 4u + (size_t)i * 8u;
            qn_put32le(ent, (uint32_t)s0);
            qn_put32le(ent + 4, (uint32_t)(s1 - s0));
        }
    }
    if (e.wr.err != QN_OK) return e.wr.err;
    qn_put32le(dst + 24, e.wr.tag_count);
    if (out_size) *out_size = e.wr.pos;
    return QN_OK;
}

size_t qn_encode_bound(const qn_desc *src)
{
    qn_fmt f;
    qn_img img;
    uint64_t full = 0, tails = 0, samples = 0, total;
    uint64_t cw, ch;
    int i, err;
    if (!src) return 0;
    err = qn_bind_desc(src, &img, &f);
    if (err != QN_OK) return 0;
    err = qn_validate_options(&src->options, f.model, f.sampling);
    if (err != QN_OK) return 0;
    cw = qn_cw(src->width, f.sampling);
    ch = qn_ch(src->height, f.sampling);
    if (f.model == QN_MODEL_RGB) {
        for (i = 0; i < (int)f.channels; ++i) {
            full += (uint64_t)src->height * (src->width / 16u);
            tails += (uint64_t)src->height * ((src->width % 16u) ? 1u : 0u);
        }
        samples = (uint64_t)src->width * src->height * f.channels;
    } else {
        full += (uint64_t)src->height * (src->width / 16u);
        tails += (uint64_t)src->height * ((src->width % 16u) ? 1u : 0u);
        for (i = 0; i < 2; ++i) {
            full += ch * (cw / 16u);
            tails += ch * ((cw % 16u) ? 1u : 0u);
        }
        samples = (uint64_t)src->width * src->height + 2u * cw * ch;
        if (f.alpha) {
            full += (uint64_t)src->height * (src->width / 16u);
            tails += (uint64_t)src->height * ((src->width % 16u) ? 1u : 0u);
            samples += (uint64_t)src->width * src->height;
        }
    }
    total = (uint64_t)QN_HEADER_SIZE + samples + full + 8u;
    if (src->options.tag_group != 0u) total += tails + full + tails;
    if (src->options.slice_rows != 0u) {
        total += 4u + 8u * (uint64_t)qn_slice_count_h(src->height, src->options.slice_rows);
    }
    if (total > (uint64_t)SIZE_MAX) return 0;
    return (size_t)total;
}

void qn_options_default(qn_options *opt)
{
    if (!opt) return;
    memset(opt, 0, sizeof *opt);
    opt->dict = QN_DICT_DIRECT;
    opt->diff2 = 1u;
}

int qn_format_check(uint32_t format)
{
    qn_fmt f;
    return qn_fmt_parse(format, &f) ? QN_OK : QN_ERR_FORMAT;
}

const char *qn_error_str(int err)
{
    switch (err) {
    case QN_OK: return "ok";
    case QN_ERR_ARGUMENT: return "argument";
    case QN_ERR_FORMAT: return "format";
    case QN_ERR_DIMENSION: return "dimension";
    case QN_ERR_STRIDE: return "stride";
    case QN_ERR_CAPACITY: return "capacity";
    case QN_ERR_TRUNCATED: return "truncated";
    case QN_ERR_MAGIC: return "magic";
    case QN_ERR_VERSION: return "version";
    case QN_ERR_CORRUPT: return "corrupt";
    case QN_ERR_OPTION: return "option";
    case QN_ERR_OVERFLOW: return "overflow";
    case QN_ERR_INDEX: return "index";
    case QN_ERR_TRAILING: return "trailing";
    default: return "unknown";
    }
}
