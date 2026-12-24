/* AArch64 测试驱动共用的布局描述与逻辑样本生成辅助（独立于原型实现）。 */
#include "arm64_layout.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const k_rgb_perms[31] = {
    NULL,
    "BGR", "BGRA", "RGB", "RGBA", "ARGB", "ABGR",
    "RBG", "GRB", "GBR", "BRG",
    "ARBG", "AGRB", "AGBR", "ABRG",
    "RAGB", "RABG", "GARB", "GABR", "BARG", "BAGR",
    "RGAB", "RBAG", "GRAB", "GBAR", "BRAG", "BGAR",
    "RBGA", "GRBA", "GBRA", "BRGA"
};

int arm64_format_spec(uint32_t fmt, LayoutSpec *s) {
    memset(s, 0, sizeof *s);
    if (fmt > 0xffu) return 0;
    s->fmt = fmt;
    if ((fmt & 0x80u) == 0u) {
        unsigned mode = (fmt >> 5) & 3u;
        unsigned id = fmt & 31u;
        const char *perm;
        size_t n;
        if ((mode != 0u && mode != 2u) || id < 1u || id > 30u) return 0;
        perm = k_rgb_perms[id];
        n = strlen(perm);
        s->kind = mode == 0u ? LK_RGB_PACKED : LK_RGB_PLANAR;
        s->model = 0;
        s->sampling = 0;
        s->alpha = strchr(perm, 'A') != NULL;
        s->order = (int)id;
        s->comps = (int)n;
        memcpy(s->perm, perm, n + 1u);
        return 1;
    } else {
        unsigned mode = (fmt >> 5) & 3u;
        unsigned sampling = (fmt >> 3) & 3u;
        unsigned alpha = (fmt >> 2) & 1u;
        unsigned order = fmt & 3u;
        if (mode == 3u || sampling == 3u) return 0;
        s->model = 1;
        s->sampling = (int)sampling;
        s->alpha = (int)alpha;
        s->order = (int)order;
        if (mode == 2u) {
            if (order > 1u) return 0;
            s->kind = LK_YUV_PLANAR;
        } else if (mode == 1u) {
            if (order > 1u) return 0;
            s->kind = LK_YUV_SEMI;
        } else if (sampling == 0u) {
            if (order > 1u) return 0;
            s->kind = LK_YUV_PACKED444;
        } else if (sampling == 1u) {
            if (alpha != 0u) return 0;
            s->kind = LK_YUV_PACKED422;
            s->requires_even_w = 1;
        } else {
            if (alpha != 0u || order > 1u) return 0;
            s->kind = LK_YUV_PACKED420;
            s->requires_even_w = 1;
            s->requires_even_h = 1;
        }
        return 1;
    }
}

int arm64_layout_for_dims(const LayoutSpec *s, uint32_t w, uint32_t h, Layout *L) {
    uint32_t cw, ch;
    int i;
    if (w == 0u || h == 0u) return 0;
    if (s->requires_even_w && (w & 1u)) return 0;
    if (s->requires_even_h && (h & 1u)) return 0;
    memset(L, 0, sizeof *L);
    L->spec = *s;
    if (s->model == 0) {
        if (s->kind == LK_RGB_PACKED) {
            L->nplanes = 1;
            L->plane[0].width = w;
            L->plane[0].height = h;
            L->plane[0].row_bytes = w * (uint32_t)s->comps;
        } else {
            L->nplanes = s->comps;
            for (i = 0; i < s->comps; ++i) {
                L->plane[i].width = w;
                L->plane[i].height = h;
                L->plane[i].row_bytes = w;
            }
        }
        return 1;
    }
    cw = s->sampling == 0 ? w : (w + 1u) / 2u;
    ch = s->sampling == 2 ? (h + 1u) / 2u : h;
    switch (s->kind) {
    case LK_YUV_PLANAR:
        L->nplanes = 3 + s->alpha;
        L->plane[0].width = w; L->plane[0].height = h; L->plane[0].row_bytes = w;
        L->plane[1].width = cw; L->plane[1].height = ch; L->plane[1].row_bytes = cw;
        L->plane[2].width = cw; L->plane[2].height = ch; L->plane[2].row_bytes = cw;
        if (s->alpha) { L->plane[3].width = w; L->plane[3].height = h; L->plane[3].row_bytes = w; }
        break;
    case LK_YUV_SEMI:
        L->nplanes = 2 + s->alpha;
        L->plane[0].width = w; L->plane[0].height = h; L->plane[0].row_bytes = w;
        L->plane[1].width = cw; L->plane[1].height = ch; L->plane[1].row_bytes = 2u * cw;
        if (s->alpha) { L->plane[2].width = w; L->plane[2].height = h; L->plane[2].row_bytes = w; }
        break;
    case LK_YUV_PACKED444:
        L->nplanes = 1;
        L->plane[0].width = w;
        L->plane[0].height = h;
        L->plane[0].row_bytes = w * (uint32_t)(3 + s->alpha);
        break;
    case LK_YUV_PACKED422:
        L->nplanes = 1;
        L->plane[0].width = w;
        L->plane[0].height = h;
        L->plane[0].row_bytes = 2u * w;
        break;
    case LK_YUV_PACKED420:
        /* 每对亮度行是一“组行”，每 2x2 组 6 字节：3 个机器字/双组。 */
        L->nplanes = 1;
        L->plane[0].width = w / 2u;
        L->plane[0].height = h / 2u;
        L->plane[0].row_bytes = 3u * w;
        break;
    default:
        return 0;
    }
    return 1;
}

const char *arm64_layout_kind_name(LayoutKind kind) {
    switch (kind) {
    case LK_RGB_PACKED: return "rgb-packed";
    case LK_RGB_PLANAR: return "rgb-planar";
    case LK_YUV_PLANAR: return "yuv-planar";
    case LK_YUV_SEMI: return "yuv-semi";
    case LK_YUV_PACKED444: return "yuv-packed444";
    case LK_YUV_PACKED422: return "yuv-packed422";
    case LK_YUV_PACKED420: return "yuv-packed420";
    }
    return "unknown";
}

static uint64_t mix64(uint64_t z) {
    z += UINT64_C(0x9e3779b97f4a7c15);
    z = (z ^ (z >> 30)) * UINT64_C(0xbf58476d1ce4e5b9);
    z = (z ^ (z >> 27)) * UINT64_C(0x94d049bb133111eb);
    return z ^ (z >> 31);
}

static uint8_t noise_byte(uint32_t x, uint32_t y, int ch) {
    uint64_t z = ((uint64_t)x << 32) ^ ((uint64_t)y << 16) ^
                 ((uint64_t)(uint32_t)ch * UINT64_C(0x9e3779b97f4a7c15));
    return (uint8_t)(mix64(z) >> 56);
}

static uint8_t pattern_byte(int pattern, int model, int ch,
                            uint32_t x, uint32_t y, uint32_t pw, uint32_t ph) {
    static const uint8_t rgb_flat[4] = { 30u, 90u, 150u, 210u };
    static const uint8_t yuv_flat[4] = { 60u, 110u, 170u, 220u };
    const uint8_t *flat = model == 0 ? rgb_flat : yuv_flat;
    (void)pw;
    switch (pattern) {
    case PAT_FLAT:
        return flat[ch];
    case PAT_GRADIENT:
        return (uint8_t)(flat[ch] + x + 2u * y + 11u * (uint32_t)ch);
    case PAT_DIFF4:
        return (uint8_t)(flat[ch] + 5u * x + 3u * y + 17u * (uint32_t)ch);
    case PAT_NOISE:
        return noise_byte(x, y, ch);
    case PAT_DICT:
        return (uint8_t)(7u + (x % 16u) * 13u + (uint32_t)ch * 37u);
    case PAT_WRAP:
        return (uint8_t)(((x / 16u) % 80u) * 17u + (uint32_t)ch * 53u + (x % 16u) * 3u);
    case PAT_MIXED: {
        uint32_t region = ph ? (y * 4u) / ph : 0u;
        if (region > 3u) region = 3u;
        if (region == 0u) return flat[ch];
        if (region == 1u) return (uint8_t)(flat[ch] + x + 2u * y + 11u * (uint32_t)ch);
        if (region == 2u) return (uint8_t)(7u + (x % 16u) * 13u + (uint32_t)ch * 37u);
        return noise_byte(x, y, ch);
    }
    default:
        return 0;
    }
}

int arm64_canon_make(Canon *c, int model, int sampling, int alpha,
                     uint32_t w, uint32_t h, int pattern) {
    int sx, sy;
    uint32_t cw, ch;
    int i;
    memset(c, 0, sizeof *c);
    if (w == 0u || h == 0u) return 0;
    sx = sampling == 0 ? 1 : 2;
    sy = sampling == 2 ? 2 : 1;
    cw = (w + (uint32_t)sx - 1u) / (uint32_t)sx;
    ch = (h + (uint32_t)sy - 1u) / (uint32_t)sy;
    c->model = model;
    c->sampling = sampling;
    c->alpha = alpha;
    c->w = w; c->h = h;
    c->cw = model == 0 ? w : cw;
    c->ch = model == 0 ? h : ch;
    for (i = 0; i < (model == 0 ? 3 : 3); ++i) {
        size_t n = (size_t)w * h;
        if (model == 1 && (i == 1 || i == 2)) n = (size_t)cw * ch;
        c->p[i] = (uint8_t *)malloc(n ? n : 1u);
        if (!c->p[i]) { arm64_canon_free(c); return 0; }
        memset(c->p[i], 0, n);
    }
    if (alpha) {
        c->p[3] = (uint8_t *)malloc((size_t)w * h);
        if (!c->p[3]) { arm64_canon_free(c); return 0; }
    }
    for (i = 0; i < 3; ++i) {
        uint32_t pw = (model == 1 && (i == 1 || i == 2)) ? cw : w;
        uint32_t ph = (model == 1 && (i == 1 || i == 2)) ? ch : h;
        uint32_t x, y;
        for (y = 0; y < ph; ++y)
            for (x = 0; x < pw; ++x)
                c->p[i][(size_t)y * pw + x] = pattern_byte(pattern, model, i, x, y, pw, ph);
    }
    if (alpha) {
        uint32_t x, y;
        for (y = 0; y < h; ++y)
            for (x = 0; x < w; ++x)
                c->p[3][(size_t)y * w + x] = pattern_byte(pattern, model, 3, x, y, w, h);
    }
    return 1;
}

void arm64_canon_free(Canon *c) {
    int i;
    for (i = 0; i < 4; ++i) {
        free(c->p[i]);
        c->p[i] = NULL;
    }
}

int arm64_owned_alloc(OwnedBuf *o, const Layout *L, size_t pad_bytes, uint8_t sentinel) {
    int i;
    memset(o, 0, sizeof *o);
    o->layout = *L;
    for (i = 0; i < L->nplanes; ++i) {
        size_t stride = (size_t)L->plane[i].row_bytes + pad_bytes;
        size_t cap = stride * (size_t)L->plane[i].height;
        uint8_t *p;
        if (stride < (size_t)L->plane[i].row_bytes) return 0;
        if (L->plane[i].height != 0u && cap / (size_t)L->plane[i].height != stride) return 0;
        p = (uint8_t *)malloc(cap ? cap : 1u);
        if (!p) return 0;
        memset(p, sentinel, cap ? cap : 1u);
        o->data[i] = p;
        o->stride[i] = stride;
        o->cap[i] = cap;
    }
    return 1;
}

void arm64_owned_free(OwnedBuf *o) {
    int i;
    for (i = 0; i < 5; ++i) {
        free(o->data[i]);
        o->data[i] = NULL;
    }
}

static uint8_t rgb_chan(const Canon *c, char name, uint32_t x, uint32_t y) {
    size_t idx = (size_t)y * c->w + x;
    switch (name) {
    case 'R': return c->p[0][idx];
    case 'G': return c->p[1][idx];
    case 'B': return c->p[2][idx];
    case 'A': return c->p[3] ? c->p[3][idx] : (uint8_t)0xffu;
    default: return 0;
    }
}

void arm64_serialize(const Layout *L, const Canon *c,
                     uint8_t *const *data, const size_t *strides) {
    const LayoutSpec *s = &L->spec;
    uint32_t x, y;
    int i;
    if (s->kind == LK_RGB_PACKED) {
        int comps = s->comps;
        for (y = 0; y < c->h; ++y) {
            uint8_t *row = data[0] + (size_t)y * strides[0];
            for (x = 0; x < c->w; ++x) {
                uint8_t *px = row + (size_t)x * (size_t)comps;
                int k;
                for (k = 0; k < comps; ++k) px[k] = rgb_chan(c, s->perm[k], x, y);
            }
        }
        return;
    }
    if (s->kind == LK_RGB_PLANAR) {
        for (i = 0; i < s->comps; ++i) {
            for (y = 0; y < c->h; ++y)
                for (x = 0; x < c->w; ++x)
                    data[i][(size_t)y * strides[i] + x] = rgb_chan(c, s->perm[i], x, y);
        }
        return;
    }
    if (s->kind == LK_YUV_PLANAR) {
        for (y = 0; y < c->h; ++y)
            for (x = 0; x < c->w; ++x)
                data[0][(size_t)y * strides[0] + x] = c->p[0][(size_t)y * c->w + x];
        for (i = 1; i <= 2; ++i) {
            int ch = s->order == 0 ? i : 3 - i;
            for (y = 0; y < c->ch; ++y)
                for (x = 0; x < c->cw; ++x)
                    data[i][(size_t)y * strides[i] + x] = c->p[ch][(size_t)y * c->cw + x];
        }
        if (s->alpha) {
            for (y = 0; y < c->h; ++y)
                for (x = 0; x < c->w; ++x)
                    data[3][(size_t)y * strides[3] + x] = c->p[3][(size_t)y * c->w + x];
        }
        return;
    }
    if (s->kind == LK_YUV_SEMI) {
        for (y = 0; y < c->h; ++y)
            for (x = 0; x < c->w; ++x)
                data[0][(size_t)y * strides[0] + x] = c->p[0][(size_t)y * c->w + x];
        for (y = 0; y < c->ch; ++y) {
            uint8_t *row = data[1] + (size_t)y * strides[1];
            for (x = 0; x < c->cw; ++x) {
                uint8_t u = c->p[1][(size_t)y * c->cw + x];
                uint8_t v = c->p[2][(size_t)y * c->cw + x];
                row[2u * x] = s->order == 0 ? u : v;
                row[2u * x + 1u] = s->order == 0 ? v : u;
            }
        }
        if (s->alpha) {
            for (y = 0; y < c->h; ++y)
                for (x = 0; x < c->w; ++x)
                    data[2][(size_t)y * strides[2] + x] = c->p[3][(size_t)y * c->w + x];
        }
        return;
    }
    if (s->kind == LK_YUV_PACKED444) {
        for (y = 0; y < c->h; ++y) {
            for (x = 0; x < c->w; ++x) {
                uint8_t *px = data[0] + (size_t)y * strides[0] + (size_t)x * (size_t)(3 + s->alpha);
                int k = 0;
                size_t idx = (size_t)y * c->w + x;
                if (s->alpha) px[k++] = c->p[3][idx];
                px[k++] = c->p[0][idx];
                if (s->order == 0) { px[k++] = c->p[1][idx]; px[k++] = c->p[2][idx]; }
                else { px[k++] = c->p[2][idx]; px[k++] = c->p[1][idx]; }
            }
        }
        return;
    }
    if (s->kind == LK_YUV_PACKED422) {
        for (y = 0; y < c->h; ++y) {
            uint8_t *row = data[0] + (size_t)y * strides[0];
            for (x = 0; x < c->w; x += 2u) {
                uint8_t *px = row + (size_t)x * 2u;
                uint8_t y0 = c->p[0][(size_t)y * c->w + x];
                uint8_t y1 = c->p[0][(size_t)y * c->w + x + 1u];
                uint8_t u = c->p[1][(size_t)y * c->cw + x / 2u];
                uint8_t v = c->p[2][(size_t)y * c->cw + x / 2u];
                switch (s->order) {
                case 0: px[0] = y0; px[1] = u; px[2] = y1; px[3] = v; break;
                case 1: px[0] = u; px[1] = y0; px[2] = v; px[3] = y1; break;
                case 2: px[0] = y0; px[1] = v; px[2] = y1; px[3] = u; break;
                default: px[0] = v; px[1] = y0; px[2] = u; px[3] = y1; break;
                }
            }
        }
        return;
    }
    if (s->kind == LK_YUV_PACKED420) {
        for (y = 0; y < c->h / 2u; ++y) {
            for (x = 0; x < c->w / 2u; ++x) {
                uint8_t *px = data[0] + (size_t)y * strides[0] + (size_t)x * 6u;
                uint32_t sy = 2u * y;
                uint32_t sx = 2u * x;
                uint8_t u = c->p[1][(size_t)y * c->cw + x];
                uint8_t v = c->p[2][(size_t)y * c->cw + x];
                px[0] = c->p[0][(size_t)sy * c->w + sx];
                px[1] = c->p[0][(size_t)sy * c->w + sx + 1u];
                px[2] = c->p[0][(size_t)(sy + 1u) * c->w + sx];
                px[3] = c->p[0][(size_t)(sy + 1u) * c->w + sx + 1u];
                px[4] = s->order == 0 ? u : v;
                px[5] = s->order == 0 ? v : u;
            }
        }
    }
}

qn_desc arm64_make_encode_desc(const OwnedBuf *o, uint32_t fmt, uint32_t w, uint32_t h,
                               const qn_options *opt) {
    qn_desc d;
    int i;
    memset(&d, 0, sizeof d);
    d.width = w; d.height = h; d.format = fmt;
    if (opt) d.options = *opt;
    for (i = 0; i < o->layout.nplanes; ++i) {
        d.planes[i].data = o->data[i];
        d.planes[i].stride = o->stride[i];
        d.planes[i].capacity = o->cap[i];
    }
    return d;
}

qn_desc arm64_make_decode_desc(OwnedBuf *o, uint32_t fmt, uint32_t w, uint32_t h,
                               int fill_dims, const qn_options *opt) {
    qn_desc d;
    int i;
    memset(&d, 0, sizeof d);
    if (fill_dims) { d.width = w; d.height = h; }
    d.format = fmt;
    if (opt) d.options = *opt;
    for (i = 0; i < o->layout.nplanes; ++i) {
        d.planes[i].data = o->data[i];
        d.planes[i].stride = o->stride[i];
        d.planes[i].capacity = o->cap[i];
    }
    return d;
}

uint64_t arm64_fnv64(const uint8_t *data, size_t size) {
    uint64_t h = UINT64_C(1469598103934665603);
    size_t i;
    for (i = 0; i < size; ++i) {
        h ^= (uint64_t)data[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}
