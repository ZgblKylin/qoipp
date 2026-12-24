/* QOI Next 原型 AArch64 错误路径测试驱动（纯 C99）。 */
#include "arm64_layout.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_pass = 0;
static long g_fail = 0;

static void failf(const char *scope, const char *fmt, ...) {
    va_list ap;
    printf("  FAIL [%s] ", scope);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static int check_int(const char *scope, const char *what, long got, long want) {
    if (got == want) { g_pass++; return 1; }
    failf(scope, "%s: got %ld (%s), want %ld", what, got,
          got >= 0 && got <= 13 ? qn_error_str((int)got) : "n/a", want);
    g_fail++;
    return 0;
}

static int check_true(const char *scope, const char *what, int cond) {
    if (cond) { g_pass++; return 1; }
    failf(scope, "%s", what);
    g_fail++;
    return 0;
}

static uint32_t rd32le(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 255u); p[1] = (uint8_t)((v >> 8) & 255u);
    p[2] = (uint8_t)((v >> 16) & 255u); p[3] = (uint8_t)((v >> 24) & 255u);
}

typedef struct {
    LayoutSpec spec;
    Canon canon;
    OwnedBuf src;
    qn_options opt;
    uint8_t *stream;
    size_t len;
    size_t bound;
} Base;

static void base_free(Base *b) {
    free(b->stream); b->stream = NULL;
    arm64_owned_free(&b->src);
    arm64_canon_free(&b->canon);
}

static int base_init(Base *b, uint32_t fmt, uint32_t w, uint32_t h,
                     int pattern, const qn_options *opt) {
    Layout lay;
    qn_desc ed;
    size_t n = 0;
    memset(b, 0, sizeof *b);
    if (!arm64_format_spec(fmt, &b->spec)) return 0;
    if (opt) b->opt = *opt;
    if (!arm64_layout_for_dims(&b->spec, w, h, &lay)) return 0;
    if (!arm64_canon_make(&b->canon, b->spec.model, b->spec.sampling, b->spec.alpha, w, h, pattern)) return 0;
    if (!arm64_owned_alloc(&b->src, &lay, 0u, 0xA5u)) return 0;
    arm64_serialize(&lay, &b->canon, b->src.data, b->src.stride);
    ed = arm64_make_encode_desc(&b->src, fmt, w, h, opt);
    b->bound = qn_encode_bound(&ed);
    if (b->bound == 0) return 0;
    b->stream = (uint8_t *)malloc(b->bound);
    if (!b->stream) return 0;
    memset(b->stream, 0xCC, b->bound);
    if (qn_encode(&ed, b->stream, b->bound, &n) != QN_OK) return 0;
    b->len = n;
    return 1;
}

static int make_owned(OwnedBuf *o, Layout *lay, uint32_t fmt, uint32_t w, uint32_t h, size_t pad) {
    LayoutSpec spec;
    memset(o, 0, sizeof *o);
    if (!arm64_format_spec(fmt, &spec)) return 0;
    if (!arm64_layout_for_dims(&spec, w, h, lay)) return 0;
    return arm64_owned_alloc(o, lay, pad, 0x5Au);
}

static qn_desc dec_desc(OwnedBuf *o, uint32_t fmt, uint32_t w, uint32_t h, uint8_t swar) {
    qn_options dopt;
    memset(&dopt, 0, sizeof dopt);
    dopt.swar = swar;
    return arm64_make_decode_desc(o, fmt, w, h, 1, &dopt);
}

static void expect_decode_err(const char *scope, const char *what,
                              const uint8_t *stream, size_t size,
                              uint32_t fmt, uint32_t w, uint32_t h, int want) {
    OwnedBuf o;
    Layout lay;
    qn_desc dd;
    size_t consumed = 777u;
    int err;
    if (!make_owned(&o, &lay, fmt, w, h, 0u)) {
        failf(scope, "%s: cannot allocate dst layout fmt=0x%02X %ux%u", what, (unsigned)fmt, (unsigned)w, (unsigned)h);
        g_fail++;
        return;
    }
    dd = dec_desc(&o, fmt, w, h, 0);
    err = qn_decode(stream, size, &dd, &consumed);
    check_int(scope, what, err, want);
    arm64_owned_free(&o);
}

static void test_null_and_names(const Base *base) {
    const char *scope = "null/arg";
    uint8_t tiny[32];
    size_t n = 12345;
    qn_desc ed = arm64_make_encode_desc(&base->src, base->spec.fmt, 32u, 16u, NULL);
    uint8_t guard[64];
    memset(tiny, 0, sizeof tiny);
    memset(guard, 0xCC, sizeof guard);

    check_true(scope, "qn_error_str(QN_OK) known", qn_error_str(QN_OK) != NULL && strcmp(qn_error_str(QN_OK), "unknown") != 0);
    {
        int e;
        for (e = QN_OK; e <= QN_ERR_TRAILING; ++e) {
            const char *s = qn_error_str(e);
            if (!s || strcmp(s, "unknown") == 0 || s[0] == 0) {
                failf(scope, "qn_error_str(%d) not descriptive: %s", e, s ? s : "(null)");
                g_fail++;
            } else g_pass++;
        }
    }
    check_true(scope, "qn_error_str(unknown) == \"unknown\"", strcmp(qn_error_str(999), "unknown") == 0);
    check_int(scope, "qn_encode_bound(NULL)", (long)qn_encode_bound(NULL), 0);
    check_int(scope, "qn_encode(NULL,dst,..)", qn_encode(NULL, guard, sizeof guard, &n), QN_ERR_ARGUMENT);
    check_int(scope, "qn_encode(ed,NULL,..)", qn_encode(&ed, NULL, sizeof guard, &n), QN_ERR_ARGUMENT);
    check_int(scope, "qn_decode_info(NULL,..)", qn_decode_info(NULL, base->len, NULL), QN_ERR_ARGUMENT);
    check_int(scope, "qn_decode_info(src,NULL)", qn_decode_info(base->stream, base->len, NULL), QN_ERR_ARGUMENT);
    {
        OwnedBuf o; Layout lay; qn_desc dd;
        make_owned(&o, &lay, base->spec.fmt, 32u, 16u, 0u);
        dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0);
        check_int(scope, "qn_decode(NULL,..)", qn_decode(NULL, base->len, &dd, NULL), QN_ERR_ARGUMENT);
        check_int(scope, "qn_decode(src,NULL,..)", qn_decode(base->stream, base->len, NULL, NULL), QN_ERR_ARGUMENT);
        check_int(scope, "qn_decode_slice(NULL stream,..)", qn_decode_slice(NULL, base->len, 0, &dd), QN_ERR_ARGUMENT);
        check_int(scope, "qn_decode_slice(NULL dst,..)", qn_decode_slice(base->stream, base->len, 0, NULL), QN_ERR_ARGUMENT);
        arm64_owned_free(&o);
    }
    qn_options_default(NULL); /* 不应崩溃 */
    g_pass++;
}

static void expect_encode_err(const char *scope, const char *what,
                              const qn_desc *ed, uint8_t *dst, size_t cap, int want) {
    size_t n = 999u;
    int err = qn_encode(ed, dst, cap, &n);
    check_int(scope, what, err, want);
}

static void test_encode_descriptor_errors(const Base *base) {
    const char *scope = "encode/desc";
    uint8_t *scratch = (uint8_t *)malloc(base->bound + 64u);
    size_t scratch_cap = base->bound + 64u;
    qn_desc good;
    int i;
    if (!scratch) { failf(scope, "malloc failed"); g_fail++; return; }
    memset(scratch, 0xCC, scratch_cap);
    good = arm64_make_encode_desc(&base->src, base->spec.fmt, 32u, 16u, &base->opt);
    {
        qn_desc e = good; e.width = 0; expect_encode_err(scope, "width=0", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
    }
    {
        qn_desc e = good; e.height = 0; expect_encode_err(scope, "height=0", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
    }
    {
        qn_desc e = good; e.width = 65536u; expect_encode_err(scope, "width=65536", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
    }
    {
        qn_desc e = good; e.height = 65536u; expect_encode_err(scope, "height=65536", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
    }
    {
        qn_desc e = good; e.format = 0u; expect_encode_err(scope, "format=0x00", &e, scratch, scratch_cap, QN_ERR_FORMAT);
    }
    {
        qn_desc e = good; e.format = 0x8Cu; expect_encode_err(scope, "format=0x8C reserved", &e, scratch, scratch_cap, QN_ERR_FORMAT);
    }
    {
        qn_desc e = good; e.format = 0x100u; expect_encode_err(scope, "format=0x100 high bits", &e, scratch, scratch_cap, QN_ERR_FORMAT);
    }
    {
        qn_desc e = good; e.planes[0].stride = base->src.layout.plane[0].row_bytes - 1u;
        expect_encode_err(scope, "stride < row_bytes", &e, scratch, scratch_cap, QN_ERR_STRIDE);
    }
    {
        qn_desc e = good; size_t need = base->src.stride[0] * (base->src.layout.plane[0].height - 1u)
                                        + base->src.layout.plane[0].row_bytes;
        e.planes[0].capacity = need - 1u;
        expect_encode_err(scope, "capacity < required", &e, scratch, scratch_cap, QN_ERR_CAPACITY);
    }
    {
        qn_desc e = good; e.planes[0].data = NULL;
        expect_encode_err(scope, "plane data NULL", &e, scratch, scratch_cap, QN_ERR_ARGUMENT);
    }
    /* packed 4:2:2 / 4:2:0 的奇数尺寸拒绝。 */
    {
        Base yb;
        qn_options opt;
        qn_options_default(&opt);
        if (base_init(&yb, QN_FMT_YUYV, 32u, 8u, PAT_MIXED, &opt)) {
            qn_desc e = arm64_make_encode_desc(&yb.src, QN_FMT_YUYV, 32u, 8u, &yb.opt);
            e.width = 31u;
            expect_encode_err(scope, "YUYV odd width", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
            base_free(&yb);
        } else { failf(scope, "cannot init YUYV base"); g_fail++; }
    }
    {
        Base yb;
        qn_options opt;
        qn_options_default(&opt);
        if (base_init(&yb, 0x90u, 32u, 16u, PAT_MIXED, &opt)) {
            qn_desc e = arm64_make_encode_desc(&yb.src, 0x90u, 32u, 16u, &yb.opt);
            e.width = 31u;
            expect_encode_err(scope, "packed420 odd width", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
            e = arm64_make_encode_desc(&yb.src, 0x90u, 32u, 16u, &yb.opt);
            e.height = 15u;
            expect_encode_err(scope, "packed420 odd height", &e, scratch, scratch_cap, QN_ERR_DIMENSION);
            base_free(&yb);
        } else { failf(scope, "cannot init packed420 base"); g_fail++; }
    }
    /* 非法 options。 */
    for (i = 0; i < 7; ++i) {
        qn_desc e = good;
        char what[64];
        e.options.reserved[i] = 1u;
        snprintf(what, sizeof what, "options.reserved[%d]=1", i);
        expect_encode_err(scope, what, &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.dict = 3u;
        expect_encode_err(scope, "options.dict=3", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.diff2 = 2u;
        expect_encode_err(scope, "options.diff2=2", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.rgb_transform = 2u;
        expect_encode_err(scope, "options.rgb_transform=2", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.pred420 = 6u;
        expect_encode_err(scope, "options.pred420=6", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.long_match = 2u;
        expect_encode_err(scope, "options.long_match=2", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.swar = 2u;
        expect_encode_err(scope, "options.swar=2", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        static const uint8_t bad_tg[] = { 1u, 8u, 24u, 33u, 255u };
        size_t k;
        for (k = 0; k < sizeof bad_tg / sizeof bad_tg[0]; ++k) {
            qn_desc e = good;
            char what[64];
            e.options.tag_group = bad_tg[k];
            snprintf(what, sizeof what, "options.tag_group=%u", (unsigned)bad_tg[k]);
            expect_encode_err(scope, what, &e, scratch, scratch_cap, QN_ERR_OPTION);
        }
    }
    {
        qn_desc e = good; e.options.rgb_transform = 1u; /* RGB 上合法，不应报选项错误 */
        expect_encode_err(scope, "RGB rgb_transform=1 accepted", &e, scratch, scratch_cap, QN_OK);
    }
    {
        Base yb;
        qn_options opt;
        qn_options_default(&opt);
        if (base_init(&yb, QN_FMT_I420, 32u, 16u, PAT_MIXED, &opt)) {
            qn_desc e = arm64_make_encode_desc(&yb.src, QN_FMT_I420, 32u, 16u, &yb.opt);
            e.options.rgb_transform = 1u;
            expect_encode_err(scope, "YUV rgb_transform=1", &e, scratch, scratch_cap, QN_ERR_OPTION);
            e = arm64_make_encode_desc(&yb.src, QN_FMT_I420, 32u, 16u, &yb.opt);
            e.options.pred420 = QN_PRED_UP;
            expect_encode_err(scope, "I420 pred420=UP accepted", &e, scratch, scratch_cap, QN_OK);
            e = arm64_make_encode_desc(&yb.src, QN_FMT_I420, 32u, 16u, &yb.opt);
            e.options.slice_rows = 1u;
            expect_encode_err(scope, "I420 slice_rows=1 (odd)", &e, scratch, scratch_cap, QN_ERR_OPTION);
            e = arm64_make_encode_desc(&yb.src, QN_FMT_I420, 32u, 16u, &yb.opt);
            e.options.slice_rows = 3u;
            expect_encode_err(scope, "I420 slice_rows=3 (odd)", &e, scratch, scratch_cap, QN_ERR_OPTION);
            base_free(&yb);
        } else { failf(scope, "cannot init I420 base"); g_fail++; }
    }
    {
        qn_desc e = good; e.options.pred420 = QN_PRED_UP;
        expect_encode_err(scope, "RGB pred420=UP", &e, scratch, scratch_cap, QN_ERR_OPTION);
    }
    {
        qn_desc e = good; e.options.dict = 3u;
        check_int(scope, "qn_encode_bound with invalid option", (long)qn_encode_bound(&e), 0);
    }
    {
        qn_desc e = good; e.format = 0u;
        check_int(scope, "qn_encode_bound with invalid format", (long)qn_encode_bound(&e), 0);
    }
    {
        qn_desc e = good; e.width = 0u;
        check_int(scope, "qn_encode_bound with zero width", (long)qn_encode_bound(&e), 0);
    }
    /* 所有布局族：逐平面检查 data/stride/capacity 校验。 */
    {
        static const uint32_t fmts[] = {
            QN_FMT_RGB24, 0x44u, QN_FMT_I420, QN_FMT_NV12, 0x90u,
            QN_FMT_YUYV, QN_FMT_YUVA420, 0xB4u, QN_FMT_NV16, QN_FMT_AYUV
        };
        size_t fi;
        for (fi = 0; fi < sizeof fmts / sizeof fmts[0]; ++fi) {
            Base fb;
            qn_options opt;
            int p;
            char tag[80];
            qn_options_default(&opt);
            snprintf(tag, sizeof tag, "fmt=0x%02X", (unsigned)fmts[fi]);
            if (!base_init(&fb, fmts[fi], 32u, 16u, PAT_MIXED, &opt)) {
                failf(scope, "%s cannot init base", tag); g_fail++; continue;
            }
            for (p = 0; p < fb.src.layout.nplanes; ++p) {
                qn_desc e = arm64_make_encode_desc(&fb.src, fmts[fi], 32u, 16u, &fb.opt);
                char what[160];
                size_t need = fb.src.stride[p] * ((size_t)fb.src.layout.plane[p].height - 1u)
                                + fb.src.layout.plane[p].row_bytes;
                snprintf(what, sizeof what, "%s plane%d data=NULL", tag, p);
                e.planes[p].data = NULL;
                expect_encode_err(scope, what, &e, scratch, scratch_cap, QN_ERR_ARGUMENT);
                e = arm64_make_encode_desc(&fb.src, fmts[fi], 32u, 16u, &fb.opt);
                snprintf(what, sizeof what, "%s plane%d stride=row_bytes-1", tag, p);
                e.planes[p].stride = fb.src.layout.plane[p].row_bytes - 1u;
                expect_encode_err(scope, what, &e, scratch, scratch_cap, QN_ERR_STRIDE);
                e = arm64_make_encode_desc(&fb.src, fmts[fi], 32u, 16u, &fb.opt);
                snprintf(what, sizeof what, "%s plane%d capacity=need-1", tag, p);
                e.planes[p].capacity = need - 1u;
                expect_encode_err(scope, what, &e, scratch, scratch_cap, QN_ERR_CAPACITY);
            }
            base_free(&fb);
        }
    }
    free(scratch);
}

static void test_encode_capacity(const Base *base) {
    const char *scope = "encode/capacity";
    size_t cap = base->bound + 64u;
    uint8_t *buf = (uint8_t *)malloc(cap);
    qn_desc ed = arm64_make_encode_desc(&base->src, base->spec.fmt, 32u, 16u, &base->opt);
    size_t n = 0;
    int i;
    if (!buf) { failf(scope, "malloc failed"); g_fail++; return; }
    check_true(scope, "actual <= bound", base->len <= base->bound);
    memset(buf, 0xCC, cap);
    n = 12345u;
    check_int(scope, "dst_cap=0", qn_encode(&ed, buf, 0u, &n), QN_ERR_CAPACITY);
    check_int(scope, "dst_cap=31", qn_encode(&ed, buf, 31u, &n), QN_ERR_CAPACITY);
    memset(buf, 0xCC, cap);
    check_int(scope, "dst_cap=len-1", qn_encode(&ed, buf, base->len - 1u, &n), QN_ERR_CAPACITY);
    for (i = 0; i < 16; ++i) {
        if (buf[base->len - 1u + (size_t)i] != 0xCCu) {
            failf(scope, "qn_encode wrote past dst_cap=len-1 at byte %lu", (unsigned long)(base->len - 1u + (size_t)i));
            g_fail++;
            break;
        }
    }
    if (i == 16) g_pass++;
    memset(buf, 0xCC, cap);
    n = 0;
    check_int(scope, "dst_cap=len exact", qn_encode(&ed, buf, base->len, &n), QN_OK);
    check_int(scope, "out_size==len (exact cap)", (long)n, (long)base->len);
    n = 0;
    check_int(scope, "dst_cap=bound", qn_encode(&ed, buf, base->bound, &n), QN_OK);
    check_int(scope, "out_size==len (bound cap)", (long)n, (long)base->len);
    if (base->bound > base->len) {
        memset(buf, 0xCC, cap);
        check_int(scope, "dst_cap=bound-1 still >= len -> OK", qn_encode(&ed, buf, base->bound - 1u, &n), QN_OK);
        check_int(scope, "out_size==len (bound-1 cap)", (long)n, (long)base->len);
    } else {
        check_true(scope, "bound == len, no bound-1 case", base->bound == base->len);
    }
    memset(buf, 0xCC, cap);
    check_int(scope, "out_size=NULL allowed", qn_encode(&ed, buf, base->bound, NULL), QN_OK);
    free(buf);
}

static void test_decode_header_and_payload_errors(const Base *base) {
    const char *scope = "decode/header-payload";
    size_t cap = base->len + 64u;
    uint8_t *tmp = (uint8_t *)malloc(cap);
    uint8_t *big = (uint8_t *)malloc(cap);
    qn_info info;
    size_t i;
    int err;
    if (!tmp || !big) { failf(scope, "malloc failed"); g_fail++; free(tmp); free(big); return; }
    memset(tmp, 0, cap);
    {
        static const size_t cuts[] = { 0u, 1u, 4u, 31u };
        for (i = 0; i < sizeof cuts / sizeof cuts[0]; ++i) {
            char what[64];
            snprintf(what, sizeof what, "qn_decode_info src_size=%lu", (unsigned long)cuts[i]);
            check_int(scope, what, qn_decode_info(base->stream, cuts[i], &info), QN_ERR_TRUNCATED);
        }
    }
    /* 只给 32 字节头：decode_info 应成功且字段正确（不读取载荷）。 */
    memset(&info, 0xA5, sizeof info);
    err = qn_decode_info(base->stream, 32u, &info);
    check_int(scope, "qn_decode_info(header only) OK", err, QN_OK);
    if (err == QN_OK) {
        check_int(scope, "info.width/height header only", (long)info.width * 100000L + (long)info.height, 32L * 100000L + 16L);
        check_int(scope, "info.model RGB", (long)info.model, QN_MODEL_RGB);
        check_int(scope, "info.alpha 0", (long)info.alpha, 0);
    }
    /* magic / version 错误。 */
    memcpy(tmp, base->stream, base->len); tmp[0] = (uint8_t)'X';
    check_int(scope, "bad magic via decode_info", qn_decode_info(tmp, base->len, &info), QN_ERR_MAGIC);
    expect_decode_err(scope, "bad magic via decode", tmp, base->len, base->spec.fmt, 32u, 16u, QN_ERR_MAGIC);
    memcpy(tmp, base->stream, base->len); tmp[4] = 2u;
    check_int(scope, "bad version via decode_info", qn_decode_info(tmp, base->len, &info), QN_ERR_VERSION);
    expect_decode_err(scope, "bad version via decode", tmp, base->len, base->spec.fmt, 32u, 16u, QN_ERR_VERSION);
    {
        static const size_t reserved_pos[] = { 21u, 22u, 23u, 28u, 29u, 30u, 31u };
        for (i = 0; i < sizeof reserved_pos / sizeof reserved_pos[0]; ++i) {
            char what[80];
            memcpy(tmp, base->stream, base->len);
            tmp[reserved_pos[i]] = 1u;
            snprintf(what, sizeof what, "reserved header byte [%lu]=1", (unsigned long)reserved_pos[i]);
            check_int(scope, what, qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
        }
    }
    memcpy(tmp, base->stream, base->len); tmp[5] = 2u;
    check_int(scope, "header model=2", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); tmp[6] = 3u;
    check_int(scope, "header sampling=3", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); tmp[7] = 2u;
    check_int(scope, "header alpha=2", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); tmp[6] = 1u;
    check_int(scope, "RGB header sampling=1", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 8, 0u);
    check_int(scope, "header width=0", qn_decode_info(tmp, base->len, &info), QN_ERR_DIMENSION);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 12, 0u);
    check_int(scope, "header height=0", qn_decode_info(tmp, base->len, &info), QN_ERR_DIMENSION);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 8, 65536u);
    check_int(scope, "header width=65536", qn_decode_info(tmp, base->len, &info), QN_ERR_DIMENSION);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 12, 65536u);
    check_int(scope, "header height=65536", qn_decode_info(tmp, base->len, &info), QN_ERR_DIMENSION);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 16, rd32le(tmp + 16) | 0x400u);
    check_int(scope, "header flags reserved bit10", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); wr32le(tmp + 16, (rd32le(tmp + 16) & ~0x300u) | 0x300u);
    check_int(scope, "header tag-group code 3", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    memcpy(tmp, base->stream, base->len); tmp[16] = (uint8_t)(tmp[16] | 0x10u);
    check_int(scope, "header RGB pred420=UP invalid", qn_decode_info(tmp, base->len, &info), QN_ERR_CORRUPT);
    /* YUV 头选项校验。 */
    {
        Base yb;
        qn_options opt;
        qn_options_default(&opt);
        if (base_init(&yb, QN_FMT_I420, 32u, 16u, PAT_MIXED, &opt)) {
            uint8_t *ytmp = (uint8_t *)malloc(yb.len + 16u);
            if (ytmp) {
                memcpy(ytmp, yb.stream, yb.len); ytmp[16] = (uint8_t)(ytmp[16] | 0x08u);
                check_int(scope, "header I420 rgb_transform=1 invalid", qn_decode_info(ytmp, yb.len, &info), QN_ERR_CORRUPT);
                memcpy(ytmp, yb.stream, yb.len); ytmp[20] = 1u;
                check_int(scope, "header I420 slice_rows=1 odd invalid", qn_decode_info(ytmp, yb.len, &info), QN_ERR_CORRUPT);
                memcpy(ytmp, yb.stream, yb.len); ytmp[20] = 3u;
                check_int(scope, "header I420 slice_rows=3 odd invalid", qn_decode_info(ytmp, yb.len, &info), QN_ERR_CORRUPT);
                free(ytmp);
            } else { failf(scope, "malloc ytmp failed"); g_fail++; }
            base_free(&yb);
        } else { failf(scope, "cannot init I420 base"); g_fail++; }
    }
    /* 截断：从 0 到 len-1 的每个前缀都必须报 TRUNCATED。 */
    {
        OwnedBuf o; Layout lay; int mismatches = 0;
        make_owned(&o, &lay, base->spec.fmt, 32u, 16u, 0u);
        for (i = 0; i < base->len; ++i) {
            qn_desc dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0);
            size_t consumed = 0;
            int e = qn_decode(base->stream, i, &dd, &consumed);
            if (e != QN_ERR_TRUNCATED) {
                if (mismatches < 8) failf(scope, "truncated prefix %lu returned %d (%s), want truncated", (unsigned long)i, e, qn_error_str(e));
                mismatches++; g_fail++;
            } else g_pass++;
        }
        printf("decode truncation prefixes: len=%lu mismatches=%d\n", (unsigned long)base->len, mismatches);
        arm64_owned_free(&o);
    }
    /* 尾随字节。 */
    memcpy(tmp, base->stream, base->len); tmp[base->len] = 0u;
    expect_decode_err(scope, "one trailing byte", tmp, base->len + 1u, base->spec.fmt, 32u, 16u, QN_ERR_TRAILING);
    memcpy(tmp, base->stream, base->len); memset(tmp + base->len, 0, 8u);
    expect_decode_err(scope, "8 trailing bytes", tmp, base->len + 8u, base->spec.fmt, 32u, 16u, QN_ERR_TRAILING);
    /* 非法标签：默认非 Slice 流的首个载荷字节位于偏移 32。 */
    {
        static const uint8_t bad_tags[] = { 0x06u, 0x3Fu, 0x80u, 0xFFu };
        for (i = 0; i < sizeof bad_tags / sizeof bad_tags[0]; ++i) {
            char what[80];
            memcpy(tmp, base->stream, base->len);
            tmp[32] = bad_tags[i];
            snprintf(what, sizeof what, "invalid first tag 0x%02X", (unsigned)bad_tags[i]);
            expect_decode_err(scope, what, tmp, base->len, base->spec.fmt, 32u, 16u, QN_ERR_CORRUPT);
        }
    }
    /* 未初始化 INDEX：首个块用 0x40（slot 0），此时字典为空。 */
    memcpy(tmp, base->stream, base->len); tmp[32] = 0x40u;
    expect_decode_err(scope, "INDEX uninitialized slot 0", tmp, base->len, base->spec.fmt, 32u, 16u, QN_ERR_INDEX);
    free(tmp);
    free(big);
}

static void test_decode_target_errors(const Base *base) {
    const char *scope = "decode/dst";
    OwnedBuf o;
    Layout lay;
    qn_desc dd;
    int err;
    size_t consumed;
    if (!make_owned(&o, &lay, base->spec.fmt, 32u, 16u, 0u)) { failf(scope, "make_owned failed"); g_fail++; return; }
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.width = 31u; dd.height = 16u;
    consumed = 0; err = qn_decode(base->stream, base->len, &dd, &consumed);
    check_int(scope, "dst width=31 != header width", err, QN_ERR_DIMENSION);
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.width = 0u; dd.height = 16u;
    err = qn_decode(base->stream, base->len, &dd, NULL);
    check_int(scope, "dst width=0,height=16 partial zero", err, QN_ERR_DIMENSION);
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.width = 32u; dd.height = 0u;
    err = qn_decode(base->stream, base->len, &dd, NULL);
    check_int(scope, "dst width=32,height=0 partial zero", err, QN_ERR_DIMENSION);
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.height = 17u;
    err = qn_decode(base->stream, base->len, &dd, NULL);
    check_int(scope, "dst height=17 != header height", err, QN_ERR_DIMENSION);
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.format = 0u;
    err = qn_decode(base->stream, base->len, &dd, NULL);
    check_int(scope, "dst format=0x00", err, QN_ERR_FORMAT);
    dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.format = 0x8Cu;
    err = qn_decode(base->stream, base->len, &dd, NULL);
    check_int(scope, "dst format=0x8C reserved", err, QN_ERR_FORMAT);
    /* 模型/采样/alpha 不符。 */
    expect_decode_err(scope, "RGB stream -> I420 target", base->stream, base->len, QN_FMT_I420, 32u, 16u, QN_ERR_FORMAT);
    expect_decode_err(scope, "RGB24 stream -> RGBA32 target (alpha mismatch)", base->stream, base->len, QN_FMT_RGBA32, 32u, 16u, QN_ERR_FORMAT);
    {
        Base yb;
        qn_options opt;
        qn_options_default(&opt);
        if (base_init(&yb, QN_FMT_I420, 32u, 16u, PAT_MIXED, &opt)) {
            expect_decode_err(scope, "I420 stream -> RGB24 target (model mismatch)", yb.stream, yb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_FORMAT);
            expect_decode_err(scope, "I420 stream -> I444 target (sampling mismatch)", yb.stream, yb.len, QN_FMT_I444, 32u, 16u, QN_ERR_FORMAT);
            expect_decode_err(scope, "I420 stream -> NV16 target (sampling mismatch)", yb.stream, yb.len, QN_FMT_NV16, 32u, 16u, QN_ERR_FORMAT);
            expect_decode_err(scope, "I420 stream -> YUVA420 target (alpha mismatch)", yb.stream, yb.len, QN_FMT_YUVA420, 32u, 16u, QN_ERR_FORMAT);
            expect_decode_err(scope, "I420 stream -> NV12 target OK", yb.stream, yb.len, QN_FMT_NV12, 32u, 16u, QN_OK);
            {
                Base ab;
                if (base_init(&ab, QN_FMT_YUVA420, 32u, 16u, PAT_MIXED, &opt)) {
                    expect_decode_err(scope, "YUVA420 stream -> I420 target (alpha mismatch)", ab.stream, ab.len, QN_FMT_I420, 32u, 16u, QN_ERR_FORMAT);
                    base_free(&ab);
                } else { failf(scope, "cannot init YUVA420 base"); g_fail++; }
            }
            {
                Base nb;
                if (base_init(&nb, QN_FMT_NV12, 32u, 16u, PAT_MIXED, &opt)) {
                    expect_decode_err(scope, "NV12 stream -> I444 target (sampling mismatch)", nb.stream, nb.len, QN_FMT_I444, 32u, 16u, QN_ERR_FORMAT);
                    base_free(&nb);
                } else { failf(scope, "cannot init NV12 base"); g_fail++; }
            }
            base_free(&yb);
        } else { failf(scope, "cannot init I420 base"); g_fail++; }
    }
    /* 目标平面 data/stride/capacity。 */
    {
        int p;
        for (p = 0; p < lay.nplanes; ++p) {
            size_t need = o.stride[p] * ((size_t)lay.plane[p].height - 1u) + lay.plane[p].row_bytes;
            char what[96];
            dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.planes[p].data = NULL;
            consumed = 0; err = qn_decode(base->stream, base->len, &dd, &consumed);
            snprintf(what, sizeof what, "dst plane%d data NULL", p);
            check_int(scope, what, err, QN_ERR_ARGUMENT);
            dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.planes[p].stride = lay.plane[p].row_bytes - 1u;
            err = qn_decode(base->stream, base->len, &dd, NULL);
            snprintf(what, sizeof what, "dst plane%d stride=row_bytes-1", p);
            check_int(scope, what, err, QN_ERR_STRIDE);
            dd = dec_desc(&o, base->spec.fmt, 32u, 16u, 0); dd.planes[p].capacity = need - 1u;
            err = qn_decode(base->stream, base->len, &dd, NULL);
            snprintf(what, sizeof what, "dst plane%d capacity=need-1", p);
            check_int(scope, what, err, QN_ERR_CAPACITY);
        }
    }
    arm64_owned_free(&o);
}

static void test_decode_plane_errors_on_yuv(void) {
    const char *scope = "decode/dst-yuv";
    Base yb;
    qn_options opt;
    OwnedBuf o; Layout lay;
    qn_options_default(&opt);
    if (!base_init(&yb, QN_FMT_I420, 32u, 16u, PAT_MIXED, &opt)) { failf(scope, "cannot init I420 base"); g_fail++; return; }
    if (!make_owned(&o, &lay, QN_FMT_I420, 32u, 16u, 0u)) { failf(scope, "make_owned failed"); g_fail++; base_free(&yb); return; }
    {
        int p;
        for (p = 0; p < lay.nplanes; ++p) {
            size_t need = o.stride[p] * ((size_t)lay.plane[p].height - 1u) + lay.plane[p].row_bytes;
            qn_desc dd; char what[96];
            dd = dec_desc(&o, QN_FMT_I420, 32u, 16u, 0); dd.planes[p].data = NULL;
            check_int(scope, "I420 dst data NULL", qn_decode(yb.stream, yb.len, &dd, NULL), QN_ERR_ARGUMENT);
            dd = dec_desc(&o, QN_FMT_I420, 32u, 16u, 0); dd.planes[p].stride = lay.plane[p].row_bytes - 1u;
            snprintf(what, sizeof what, "I420 dst plane%d stride short", p);
            check_int(scope, what, qn_decode(yb.stream, yb.len, &dd, NULL), QN_ERR_STRIDE);
            dd = dec_desc(&o, QN_FMT_I420, 32u, 16u, 0); dd.planes[p].capacity = need - 1u;
            snprintf(what, sizeof what, "I420 dst plane%d capacity short", p);
            check_int(scope, what, qn_decode(yb.stream, yb.len, &dd, NULL), QN_ERR_CAPACITY);
        }
    }
    arm64_owned_free(&o);
    base_free(&yb);
}

static void test_slice_stream_errors(const Base *base) {
    const char *scope = "decode/slice";
    Base sb;
    qn_options opt;
    size_t cap;
    uint8_t *tmp;
    OwnedBuf o;
    Layout lay;
    qn_desc dd;
    int err;
    size_t consumed = 0;
    qn_options_default(&opt);
    opt.slice_rows = 8u;
    if (!base_init(&sb, QN_FMT_RGB24, 32u, 16u, PAT_MIXED, &opt)) { failf(scope, "cannot init slice base"); g_fail++; return; }
    cap = sb.len + 32u;
    tmp = (uint8_t *)malloc(cap);
    if (!tmp) { failf(scope, "malloc failed"); g_fail++; base_free(&sb); return; }
    check_true(scope, "slice stream starts with 2 slices directory", sb.len > 32u + 4u + 16u);
    if (!make_owned(&o, &lay, QN_FMT_RGB24, 32u, 16u, 0u)) { failf(scope, "make_owned failed"); g_fail++; free(tmp); base_free(&sb); return; }
    /* 正常 Slice 码流整图解码应成功。 */
    dd = dec_desc(&o, QN_FMT_RGB24, 32u, 16u, 0);
    consumed = 0;
    err = qn_decode(sb.stream, sb.len, &dd, &consumed);
    check_int(scope, "valid slice stream whole decode", err, QN_OK);
    check_int(scope, "valid slice stream consumed", (long)consumed, (long)sb.len);
    /* 目录计数与头不一致。 */
    memcpy(tmp, sb.stream, sb.len); wr32le(tmp + 32u, 3u);
    expect_decode_err(scope, "slice count=3 mismatch", tmp, sb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
    /* 条目 0 偏移不是紧邻的载荷起点。 */
    memcpy(tmp, sb.stream, sb.len); wr32le(tmp + 36u, 0u);
    expect_decode_err(scope, "slice entry0 offset=0", tmp, sb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
    /* 条目 0 长度加一，与条目 1 偏移不再相接。 */
    memcpy(tmp, sb.stream, sb.len); wr32le(tmp + 40u, rd32le(tmp + 40u) + 1u);
    expect_decode_err(scope, "slice entry0 length+1 overlapping", tmp, sb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
    /* 最后条目长度超出文件。 */
    memcpy(tmp, sb.stream, sb.len); wr32le(tmp + 48u, rd32le(tmp + 48u) + 1u);
    expect_decode_err(scope, "slice last entry length+1", tmp, sb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_TRUNCATED);
    /* 截断到少一个字节。 */
    memcpy(tmp, sb.stream, sb.len);
    expect_decode_err(scope, "slice stream truncated by 1", tmp, sb.len - 1u, QN_FMT_RGB24, 32u, 16u, QN_ERR_TRUNCATED);
    /* 末尾多一个字节。 */
    memcpy(tmp, sb.stream, sb.len); tmp[sb.len] = 0u;
    expect_decode_err(scope, "slice stream trailing byte", tmp, sb.len + 1u, QN_FMT_RGB24, 32u, 16u, QN_ERR_TRAILING);
    /* qn_decode_slice 索引越界与截断。 */
    dd = dec_desc(&o, QN_FMT_RGB24, 32u, 16u, 0);
    err = qn_decode_slice(sb.stream, sb.len, 2u, &dd);
    check_int(scope, "qn_decode_slice index=2 (count=2)", err, QN_ERR_ARGUMENT);
    dd = dec_desc(&o, QN_FMT_RGB24, 32u, 16u, 0);
    err = qn_decode_slice(sb.stream, sb.len, 0u, &dd);
    check_int(scope, "qn_decode_slice valid slice0", err, QN_OK);
    dd = dec_desc(&o, QN_FMT_RGB24, 32u, 16u, 0);
    err = qn_decode_slice(sb.stream, sb.len - 1u, 0u, &dd);
    check_int(scope, "qn_decode_slice truncated stream", err, QN_ERR_TRUNCATED);
    /* 单 Slice 码流也可以当作 index=0 调用。 */
    dd = dec_desc(&o, QN_FMT_RGB24, 32u, 16u, 0);
    err = qn_decode_slice(base->stream, base->len, 0u, &dd);
    check_int(scope, "qn_decode_slice index0 on single-slice stream", err, QN_OK);
    arm64_owned_free(&o);
    free(tmp);
    base_free(&sb);
}


/* 对照 prototype/README.md 的额外契约：swar 不写入码流、解码 dst.options 仅用 swar、
   capacity=0 跳过检查、total_tags 校验、tag_group 批次损坏、decode_info 不解析 Slice 目录。 */
static void test_readme_contracts(const Base *base) {
    const char *scope = "readme/contracts";
    uint8_t *buf = (uint8_t *)malloc(base->bound + 64u);
    uint8_t *tmp = (uint8_t *)malloc(base->len + 64u);
    size_t n = 0;
    qn_desc ed;
    int err;
    if (!buf || !tmp) { failf(scope, "malloc failed"); g_fail++; free(buf); free(tmp); return; }
    /* 编码 options.swar=1 合法但只影响解码器，不进入码流；码流应与基线相同。 */
    {
        qn_options o = base->opt;
        o.swar = 1u;
        ed = arm64_make_encode_desc(&base->src, base->spec.fmt, 32u, 16u, &o);
        memset(buf, 0xCC, base->bound + 64u);
        n = 0;
        err = qn_encode(&ed, buf, base->bound, &n);
        check_int(scope, "encode options.swar=1 accepted", err, QN_OK);
        check_int(scope, "encode options.swar=1 size==baseline", (long)n, (long)base->len);
        check_true(scope, "encode options.swar=1 stream identical to baseline",
                   n == base->len && memcmp(buf, base->stream, base->len) == 0);
    }
    /* 解码时 dst->options 除 swar 外全部忽略。 */
    {
        OwnedBuf ob; Layout lay; qn_desc dd;
        if (make_owned(&ob, &lay, QN_FMT_RGB24, 32u, 16u, 0u)) {
            dd = dec_desc(&ob, QN_FMT_RGB24, 32u, 16u, 0);
            dd.options.dict = 3u;
            dd.options.diff2 = 0u;
            dd.options.rgb_transform = 1u;
            dd.options.pred420 = 5u;
            dd.options.long_match = 1u;
            dd.options.tag_group = 8u;
            dd.options.slice_rows = 1u;
            err = qn_decode(base->stream, base->len, &dd, NULL);
            check_int(scope, "decode dst.options non-swar ignored", err, QN_OK);
            arm64_owned_free(&ob);
        } else { failf(scope, "make_owned failed"); g_fail++; }
    }
    /* 调用方把 capacity 置 0 表示跳过可访问字节检查。 */
    {
        OwnedBuf ob; Layout lay; qn_desc dd;
        ed = arm64_make_encode_desc(&base->src, base->spec.fmt, 32u, 16u, &base->opt);
        ed.planes[0].capacity = 0u;
        n = 0;
        err = qn_encode(&ed, buf, base->bound, &n);
        check_int(scope, "encode capacity=0 skips check", err, QN_OK);
        check_int(scope, "encode capacity=0 out_size", (long)n, (long)base->len);
        if (make_owned(&ob, &lay, QN_FMT_RGB24, 32u, 16u, 0u)) {
            dd = dec_desc(&ob, QN_FMT_RGB24, 32u, 16u, 0);
            dd.planes[0].capacity = 0u;
            err = qn_decode(base->stream, base->len, &dd, NULL);
            check_int(scope, "decode capacity=0 skips check", err, QN_OK);
            arm64_owned_free(&ob);
        } else { failf(scope, "make_owned failed"); g_fail++; }
    }
    /* total_tags 与标签数不一致。 */
    {
        uint32_t t = rd32le(base->stream + 24u);
        memcpy(tmp, base->stream, base->len); wr32le(tmp + 24u, t + 1u);
        expect_decode_err(scope, "total_tags+1 -> CORRUPT", tmp, base->len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
        memcpy(tmp, base->stream, base->len); wr32le(tmp + 24u, t == 0u ? 1u : t - 1u);
        expect_decode_err(scope, "total_tags-1 -> CORRUPT", tmp, base->len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
    }
    /* tag_group 批次计数为 0 或超过 N 时报 CORRUPT。 */
    {
        Base gb; qn_options go;
        qn_options_default(&go);
        go.tag_group = 16u;
        if (base_init(&gb, QN_FMT_RGB24, 32u, 16u, PAT_MIXED, &go)) {
            memcpy(tmp, gb.stream, gb.len); tmp[32] = 0u;
            expect_decode_err(scope, "tag_group batch count=0", tmp, gb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
            memcpy(tmp, gb.stream, gb.len); tmp[32] = 17u;
            expect_decode_err(scope, "tag_group batch count=17 > 16", tmp, gb.len, QN_FMT_RGB24, 32u, 16u, QN_ERR_CORRUPT);
            base_free(&gb);
        } else { failf(scope, "cannot init tag_group base"); g_fail++; }
    }
    /* qn_decode_info 只读 32 字节头，不解析 Slice 目录。 */
    {
        Base sb; qn_options so; qn_info info;
        qn_options_default(&so);
        so.slice_rows = 8u;
        if (base_init(&sb, QN_FMT_RGB24, 32u, 16u, PAT_MIXED, &so)) {
            memcpy(tmp, sb.stream, sb.len); wr32le(tmp + 32u, 3u);
            memset(&info, 0, sizeof info);
            err = qn_decode_info(tmp, sb.len, &info);
            check_int(scope, "qn_decode_info ignores corrupt slice directory", err, QN_OK);
            check_int(scope, "qn_decode_info still reports header width", (long)info.width, 32L);
            base_free(&sb);
        } else { failf(scope, "cannot init slice base"); g_fail++; }
    }
    free(buf);
    free(tmp);
}

int main(void) {
    Base base;
    qn_options opt;
    qn_options_default(&opt);
    if (!base_init(&base, QN_FMT_RGB24, 32u, 16u, PAT_MIXED, &opt)) {
        printf("FAIL could not init RGB24 base stream\n");
        return 2;
    }
    test_null_and_names(&base);
    test_encode_descriptor_errors(&base);
    test_encode_capacity(&base);
    test_decode_header_and_payload_errors(&base);
    test_decode_target_errors(&base);
    test_decode_plane_errors_on_yuv();
    test_slice_stream_errors(&base);
    test_readme_contracts(&base);
    base_free(&base);
    printf("ERROR-SUMMARY pass=%ld fail=%ld\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
