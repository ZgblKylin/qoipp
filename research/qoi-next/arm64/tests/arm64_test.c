/*
 * QOI Next 原型 AArch64 功能测试驱动（纯 C99）。
 * 由 research/qoi-next/arm64/build_and_test.sh 交叉编译并在 QEMU user-mode 下运行。
 * 仅验证正确性/可构建性，不测性能。
 */
#include "arm64_layout.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static long g_pass = 0;
static long g_fail = 0;
static long g_skip = 0;

static void failf(const char *scope, const char *fmt, ...) {
    va_list ap;
    printf("  FAIL [%s] ", scope);
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

static int check_int(const char *scope, const char *what, long got, long want) {
    if (got == want) {
        g_pass++;
        return 1;
    }
    failf(scope, "%s: got %ld, want %ld", what, got, want);
    g_fail++;
    return 0;
}

static int check_true(const char *scope, const char *what, int cond) {
    if (cond) {
        g_pass++;
        return 1;
    }
    failf(scope, "%s", what);
    g_fail++;
    return 0;
}

static int check_eq_options(const char *scope, const qn_options *got, const qn_options *want);
static void options_text(const qn_options *o, char *buf, size_t cap) {
    snprintf(buf, cap, "dict=%u,diff2=%u,tr=%u,pred=%u,skip=%u,lm=%u,tg=%u,swar=%u,slice=%u",
             (unsigned)o->dict, (unsigned)o->diff2, (unsigned)o->rgb_transform,
             (unsigned)o->pred420, (unsigned)o->raw_skip, (unsigned)o->long_match,
             (unsigned)o->tag_group, (unsigned)o->swar, (unsigned)o->slice_rows);
}

static int check_eq_options(const char *scope, const qn_options *got, const qn_options *want) {
    int ok = 1;
    ok &= check_int(scope, "info.options.dict", got->dict, want->dict);
    ok &= check_int(scope, "info.options.diff2", got->diff2, want->diff2);
    ok &= check_int(scope, "info.options.rgb_transform", got->rgb_transform, want->rgb_transform);
    ok &= check_int(scope, "info.options.pred420", got->pred420, want->pred420);
    ok &= check_int(scope, "info.options.raw_skip must be clear in stream", got->raw_skip, 0);
    ok &= check_int(scope, "info.options.long_match", got->long_match, want->long_match);
    ok &= check_int(scope, "info.options.tag_group", got->tag_group, want->tag_group);
    ok &= check_int(scope, "info.options.swar must be clear in stream", got->swar, 0);
    ok &= check_int(scope, "info.options.slice_rows", got->slice_rows, want->slice_rows);
    {
        int i;
        for (i = 0; i < 7; ++i) {
            if (got->reserved[i] != 0u) {
                failf(scope, "info.options.reserved[%d] must be 0, got %u", i, (unsigned)got->reserved[i]);
                g_fail++;
                ok = 0;
            } else {
                g_pass++;
            }
        }
    }
    return ok;
}

/* 解码到指定布局并逐字节核对（含行末 padding 哨兵）。 */
static int decode_expect(const char *scope, const uint8_t *stream, size_t size,
                         uint32_t fmt, uint32_t w, uint32_t h,
                         const LayoutSpec *spec, const Canon *canon,
                         size_t pad, int fill_dims, uint8_t swar) {
    Layout layout;
    OwnedBuf dst;
    OwnedBuf expect;
    qn_options dopt;
    qn_desc dd;
    size_t consumed = 0;
    int err, i, ok = 1;
    memset(&dst, 0, sizeof dst);
    memset(&expect, 0, sizeof expect);
    memset(&dopt, 0, sizeof dopt);
    dopt.swar = swar;
    if (!arm64_layout_for_dims(spec, w, h, &layout)) {
        failf(scope, "layout_for_dims failed fmt=0x%02X %ux%u", (unsigned)fmt, (unsigned)w, (unsigned)h);
        g_fail++;
        return 0;
    }
    if (!arm64_owned_alloc(&dst, &layout, pad, 0x5Au) ||
        !arm64_owned_alloc(&expect, &layout, pad, 0x5Au)) {
        failf(scope, "owned_alloc failed");
        g_fail++;
        ok = 0;
        goto done;
    }
    arm64_serialize(&layout, canon, expect.data, expect.stride);
    dd = arm64_make_decode_desc(&dst, fmt, w, h, fill_dims, &dopt);
    err = qn_decode(stream, size, &dd, &consumed);
    if (err != QN_OK) {
        failf(scope, "qn_decode(swar=%u,fill=%d) returned %d (%s)",
              (unsigned)swar, fill_dims, err, qn_error_str(err));
        g_fail++;
        ok = 0;
        goto done;
    }
    if (!check_int(scope, "consumed", (long)consumed, (long)size)) ok = 0;
    if (!check_int(scope, "dst.width after decode", (long)dd.width, (long)w)) ok = 0;
    if (!check_int(scope, "dst.height after decode", (long)dd.height, (long)h)) ok = 0;
    for (i = 0; i < layout.nplanes; ++i) {
        if (memcmp(dst.data[i], expect.data[i], dst.cap[i]) != 0) {
            size_t k;
            for (k = 0; k < dst.cap[i]; ++k) {
                if (dst.data[i][k] != expect.data[i][k]) break;
            }
            failf(scope, "plane %d differs at byte %lu: got 0x%02X want 0x%02X (cap=%lu swar=%u fill=%d)",
                  i, (unsigned long)k,
                  k < dst.cap[i] ? (unsigned)dst.data[i][k] : 0u,
                  k < expect.cap[i] ? (unsigned)expect.data[i][k] : 0u,
                  (unsigned long)dst.cap[i], (unsigned)swar, fill_dims);
            g_fail++;
            ok = 0;
        } else {
            g_pass++;
        }
    }
done:
    arm64_owned_free(&dst);
    arm64_owned_free(&expect);
    return ok;
}

/* 编码一次，核对 info 与三种解码（目标布局 swar 0/1、源布局 fill_dims=1）。 */
static uint32_t slice_plane_vsampling(const Layout *L, int p) {
    const LayoutSpec *s = &L->spec;
    if (s->model == 0) return 1u;
    if (s->kind == LK_YUV_PLANAR && (p == 1 || p == 2) && s->sampling == 2) return 2u;
    if (s->kind == LK_YUV_SEMI && p == 1 && s->sampling == 2) return 2u;
    if (s->kind == LK_YUV_PACKED420) return 2u;
    return 1u;
}

/* 验证带 Slice 目录的码流：按索引逐片解码到同一输出，再整幅比较；越界索引须报参数错误。 */
static int verify_slices(const char *scope, const uint8_t *stream, size_t size,
                         uint32_t fmt, uint32_t w, uint32_t h,
                         const LayoutSpec *spec, const Canon *canon,
                         const qn_options *opt, size_t pad) {
    Layout layout;
    OwnedBuf dst, expect;
    qn_options dopt;
    qn_desc dd;
    size_t sc, i;
    int err, p, ok = 1;
    memset(&dst, 0, sizeof dst);
    memset(&expect, 0, sizeof expect);
    memset(&dopt, 0, sizeof dopt);
    if (!arm64_layout_for_dims(spec, w, h, &layout)) {
        failf(scope, "verify_slices: bad dims");
        g_fail++;
        return 0;
    }
    if (!arm64_owned_alloc(&dst, &layout, pad, 0x6Bu) ||
        !arm64_owned_alloc(&expect, &layout, pad, 0x6Bu)) {
        failf(scope, "verify_slices: owned_alloc failed");
        g_fail++;
        ok = 0;
        goto done;
    }
    arm64_serialize(&layout, canon, expect.data, expect.stride);
    sc = opt->slice_rows ? ((size_t)h + (size_t)opt->slice_rows - 1u) / (size_t)opt->slice_rows : 1u;
    for (i = 0; i < sc; ++i) {
        dd = arm64_make_decode_desc(&dst, fmt, w, h, 0, &dopt);
        err = qn_decode_slice(stream, size, (uint32_t)i, &dd);
        if (err != QN_OK) {
            failf(scope, "qn_decode_slice(%lu/%lu) returned %d (%s)",
                  (unsigned long)i, (unsigned long)sc, err, qn_error_str(err));
            g_fail++;
            ok = 0;
            goto done;
        }
        if (!check_int(scope, "slice decoded dst.width", (long)dd.width, (long)w)) ok = 0;
        if (!check_int(scope, "slice decoded dst.height", (long)dd.height, (long)h)) ok = 0;
    }
    for (p = 0; p < layout.nplanes; ++p) {
        if (memcmp(dst.data[p], expect.data[p], dst.cap[p]) != 0) {
            size_t k;
            for (k = 0; k < dst.cap[p]; ++k)
                if (dst.data[p][k] != expect.data[p][k]) break;
            failf(scope, "slice-decoded plane %d differs at byte %lu: got 0x%02X want 0x%02X",
                  p, (unsigned long)k,
                  k < dst.cap[p] ? (unsigned)dst.data[p][k] : 0u,
                  k < expect.cap[p] ? (unsigned)expect.data[p][k] : 0u);
            g_fail++;
            ok = 0;
        } else {
            g_pass++;
        }
    }
    {
    /* 独立 Slice：每片单独解码到全哨兵缓冲，片内必须等于期望、片外必须仍为哨兵。 */
    for (i = 0; i < sc; ++i) {
        uint32_t srow = (uint32_t)(i * (size_t)opt->slice_rows);
        uint32_t erow = srow + (uint32_t)opt->slice_rows;
        uint32_t rows_done;
        int slice_ok = 1;
        if (erow > h) erow = h;
        for (p = 0; p < layout.nplanes; ++p) memset(dst.data[p], 0x6Bu, dst.cap[p]);
        dd = arm64_make_decode_desc(&dst, fmt, w, h, 0, &dopt);
        err = qn_decode_slice(stream, size, (uint32_t)i, &dd);
        if (err != QN_OK) {
            failf(scope, "standalone qn_decode_slice(%lu/%lu) returned %d (%s)",
                  (unsigned long)i, (unsigned long)sc, err, qn_error_str(err));
            g_fail++; ok = 0; continue;
        }
        for (p = 0; p < layout.nplanes && slice_ok; ++p) {
            uint32_t sy = slice_plane_vsampling(&layout, p);
            uint32_t r0 = srow / sy;
            uint32_t r1 = (erow + sy - 1u) / sy;
            uint32_t rows = layout.plane[p].height;
            uint32_t rb = layout.plane[p].row_bytes;
            size_t st = dst.stride[p];
            for (rows_done = 0; rows_done < rows; ++rows_done) {
                const uint8_t *row = dst.data[p] + (size_t)rows_done * st;
                const uint8_t *exp = expect.data[p] + (size_t)rows_done * expect.stride[p];
                size_t k;
                if (rows_done >= r0 && rows_done < r1) {
                    if (memcmp(row, exp, rb) != 0) {
                        failf(scope, "standalone slice %lu plane %d row %u differs inside slice",
                              (unsigned long)i, p, (unsigned)rows_done);
                        g_fail++; slice_ok = 0; ok = 0; break;
                    }
                    for (k = rb; k < st; ++k) if (row[k] != 0x6Bu) {
                        failf(scope, "standalone slice %lu plane %d row %u wrote row padding at +%lu",
                              (unsigned long)i, p, (unsigned)rows_done, (unsigned long)(k - rb));
                        g_fail++; slice_ok = 0; ok = 0; break;
                    }
                } else {
                    for (k = 0; k < st; ++k) if (row[k] != 0x6Bu) {
                        failf(scope, "standalone slice %lu wrote outside its rows: plane %d row %u +%lu",
                              (unsigned long)i, p, (unsigned)rows_done, (unsigned long)k);
                        g_fail++; slice_ok = 0; ok = 0; break;
                    }
                }
                if (!slice_ok) break;
            }
        }
        if (slice_ok) g_pass++;
    }
    dd = arm64_make_decode_desc(&dst, fmt, w, h, 0, &dopt);
    err = qn_decode_slice(stream, size, (uint32_t)sc, &dd);
    }
    if (!check_int(scope, "qn_decode_slice(slice_count) error", err, QN_ERR_ARGUMENT)) ok = 0;
    err = qn_decode_slice(NULL, size, 0, &dd);
    if (!check_int(scope, "qn_decode_slice(NULL stream) error", err, QN_ERR_ARGUMENT)) ok = 0;
    err = qn_decode_slice(stream, size, 0, NULL);
    if (!check_int(scope, "qn_decode_slice(NULL dst) error", err, QN_ERR_ARGUMENT)) ok = 0;
    if (ok) g_pass++;
done:
    arm64_owned_free(&dst);
    arm64_owned_free(&expect);
    return ok;
}

/* 编码一次，核对 info 与三种解码（目标布局 swar 0/1、源布局 fill_dims=1）。 */
static int case_roundtrip(const char *name,
                          uint32_t fmt_in, uint32_t fmt_out,
                          uint32_t w, uint32_t h, int pattern,
                          const qn_options *opt,
                          size_t src_pad, size_t dst_pad) {
    LayoutSpec sin, sout;
    Layout lin, lout;
    Canon canon;
    OwnedBuf src;
    qn_desc ed;
    uint8_t *stream = NULL;
    size_t bound = 0, out_size = 0;
    qn_info info;
    long fail_before = g_fail;
    uint64_t fnv = 0;
    uint64_t src_hash[5];
    int err, i;
    char scope[256];
    char opttext[160];
    memset(&canon, 0, sizeof canon);
    memset(&src, 0, sizeof src);
    memset(&info, 0, sizeof info);
    snprintf(scope, sizeof scope, "%s", name);
    if (!arm64_format_spec(fmt_in, &sin) || !arm64_format_spec(fmt_out, &sout)) {
        failf(scope, "bad format in roundtrip request fmt_in=0x%02X fmt_out=0x%02X",
              (unsigned)fmt_in, (unsigned)fmt_out);
        g_fail++;
        return 0;
    }
    if (sin.model != sout.model || sin.sampling != sout.sampling || sin.alpha != sout.alpha) {
        failf(scope, "source/destination logical model mismatch");
        g_fail++;
        return 0;
    }
    if (!arm64_layout_for_dims(&sin, w, h, &lin) || !arm64_layout_for_dims(&sout, w, h, &lout)) {
        failf(scope, "layout_for_dims failed %ux%u", (unsigned)w, (unsigned)h);
        g_fail++;
        return 0;
    }
    if (!arm64_canon_make(&canon, sin.model, sin.sampling, sin.alpha, w, h, pattern)) {
        failf(scope, "canon_make failed");
        g_fail++;
        return 0;
    }
    if (!arm64_owned_alloc(&src, &lin, src_pad, 0xA5u)) {
        failf(scope, "owned_alloc(src) failed");
        g_fail++;
        arm64_canon_free(&canon);
        return 0;
    }
    arm64_serialize(&lin, &canon, src.data, src.stride);
    fnv = arm64_fnv64(src.data[0], src.cap[0]);
    for (i = 1; i < lin.nplanes; ++i) fnv = arm64_fnv64(src.data[i], src.cap[i]) ^ (fnv * 1099511628211ULL + (uint64_t)i);
    for (i = 0; i < 5; ++i) src_hash[i] = i < lin.nplanes ? arm64_fnv64(src.data[i], src.cap[i]) : 0u;

    ed = arm64_make_encode_desc(&src, fmt_in, w, h, opt);
    bound = qn_encode_bound(&ed);
    if (bound == 0) {
        failf(scope, "qn_encode_bound returned 0");
        g_fail++;
        goto done;
    }
    stream = (uint8_t *)malloc(bound + 16u);
    if (!stream) {
        failf(scope, "malloc(stream) failed");
        g_fail++;
        goto done;
    }
    memset(stream, 0xCC, bound + 16u);
    out_size = 0;
    err = qn_encode(&ed, stream, bound, &out_size);
    if (err != QN_OK) {
        failf(scope, "qn_encode returned %d (%s), cap=%lu", err, qn_error_str(err), (unsigned long)bound);
        g_fail++;
        goto done;
    }
    if (!check_true(scope, "out_size > 0", out_size > 0u)) goto done;
    if (!check_true(scope, "out_size <= qn_encode_bound", out_size <= bound)) goto done;
    for (i = 0; i < 16; ++i) {
        if (stream[bound + (size_t)i] != 0xCCu) {
            failf(scope, "qn_encode wrote beyond dst_cap=bound at +%d", i);
            g_fail++;
            goto done;
        }
    }
    for (i = 0; i < lin.nplanes; ++i) {
        if (arm64_fnv64(src.data[i], src.cap[i]) != src_hash[i]) {
            failf(scope, "qn_encode mutated src plane %d", i);
            g_fail++;
            goto done;
        }
    }
    memset(&info, 0xA5, sizeof info);
    err = qn_decode_info(stream, out_size, &info);
    if (err != QN_OK) {
        failf(scope, "qn_decode_info returned %d (%s)", err, qn_error_str(err));
        g_fail++;
        goto done;
    }
    if (!check_int(scope, "info.width", (long)info.width, (long)w)) goto done;
    if (!check_int(scope, "info.height", (long)info.height, (long)h)) goto done;
    if (!check_int(scope, "info.model", (long)info.model, (long)sin.model)) goto done;
    if (!check_int(scope, "info.sampling", (long)info.sampling, (long)sin.sampling)) goto done;
    if (!check_int(scope, "info.alpha", (long)info.alpha, (long)sin.alpha)) goto done;
    if (!check_eq_options(scope, &info.options, opt)) goto done;

    /* 目标布局：解码器填写宽高（fill_dims=0），先走标量路径再走 SWAR 提示。 */
    if (!decode_expect(scope, stream, out_size, fmt_out, w, h, &sout, &canon, dst_pad, 0, 0)) goto done;
    if (!decode_expect(scope, stream, out_size, fmt_out, w, h, &sout, &canon, dst_pad, 0, 1)) goto done;
    /* 回到源布局并显式给宽高（fill_dims=1）。 */
    if (!decode_expect(scope, stream, out_size, fmt_in, w, h, &sin, &canon, src_pad, 1, 0)) goto done;
    if (opt->slice_rows != 0u &&
        !verify_slices(scope, stream, out_size, fmt_out, w, h, &sout, &canon, opt, dst_pad)) goto done;

    options_text(opt, opttext, sizeof opttext);
    if (g_fail == fail_before) {
        printf("PASS %s fmt=0x%02X->0x%02X %ux%u pat=%d bytes=%lu bound=%lu fnv=%016llx %s\n",
               name, (unsigned)fmt_in, (unsigned)fmt_out, (unsigned)w, (unsigned)h,
               pattern, (unsigned long)out_size, (unsigned long)bound,
               (unsigned long long)fnv, opttext);
        g_pass++;
    } else {
        printf("FAIL %s fmt=0x%02X->0x%02X %ux%u pat=%d %s\n",
               name, (unsigned)fmt_in, (unsigned)fmt_out, (unsigned)w, (unsigned)h,
               pattern, opttext);
    }
    free(stream);
    arm64_owned_free(&src);
    arm64_canon_free(&canon);
    return g_fail == fail_before;

done:
    free(stream);
    arm64_owned_free(&src);
    arm64_canon_free(&canon);
    printf("FAIL %s fmt=0x%02X->0x%02X %ux%u pat=%d\n",
           name, (unsigned)fmt_in, (unsigned)fmt_out, (unsigned)w, (unsigned)h, pattern);
    return 0;
}

static void test_api_defaults(void) {
    qn_options o;
    int i;
    long fail_before = g_fail;
    memset(&o, 0xA5, sizeof o);
    qn_options_default(&o);
    check_int("api/defaults", "dict", o.dict, QN_DICT_DIRECT);
    check_int("api/defaults", "diff2", o.diff2, 1);
    check_int("api/defaults", "rgb_transform", o.rgb_transform, 0);
    check_int("api/defaults", "pred420", o.pred420, QN_PRED_LEFT);
    check_int("api/defaults", "raw_skip", o.raw_skip, 0);
    check_int("api/defaults", "long_match", o.long_match, 0);
    check_int("api/defaults", "tag_group", o.tag_group, 0);
    check_int("api/defaults", "swar", o.swar, 0);
    check_int("api/defaults", "slice_rows", o.slice_rows, 0);
    for (i = 0; i < 7; ++i) {
        char what[40];
        snprintf(what, sizeof what, "reserved[%d]", i);
        check_int("api/defaults", what, o.reserved[i], 0);
    }
    if (g_fail == fail_before) printf("PASS api/defaults (direct dict, diff2=1, all other fields zero)\n");
}

static void test_format_table(void) {
    unsigned i;
    unsigned valid_count = 0, accepted_count = 0, mismatches = 0;
    static const uint32_t known[] = {
        QN_FMT_RGB24, QN_FMT_RGBA32, QN_FMT_BGR24, QN_FMT_BGRA32,
        QN_FMT_ARGB32, QN_FMT_ABGR32, QN_FMT_I444, QN_FMT_I422, QN_FMT_I420,
        QN_FMT_YUVA420, QN_FMT_YV12, QN_FMT_NV12, QN_FMT_NV21, QN_FMT_NV16,
        QN_FMT_NV61, QN_FMT_YUYV, QN_FMT_UYVY, QN_FMT_YVYU, QN_FMT_VYUY,
        QN_FMT_YUV444, QN_FMT_YVU444, QN_FMT_AYUV, QN_FMT_AYVU
    };
    for (i = 0; i < 256u; ++i) {
        LayoutSpec spec;
        int spec_valid = arm64_format_spec(i, &spec);
        int rc = qn_format_check(i);
        if (spec_valid) valid_count++;
        if (rc == QN_OK) accepted_count++;
        if ((rc == QN_OK) != (spec_valid != 0)) {
            failf("format_table", "format 0x%02X: spec_valid=%d qn_format_check=%d", i, spec_valid, rc);
            g_fail++;
            mismatches++;
        } else {
            g_pass++;
        }
    }
    check_int("format_table", "valid formats expected by docs/qoi-next-spec.md", (long)valid_count, 94);
    check_int("format_table", "valid formats accepted by qn_format_check", (long)accepted_count, 94);
    check_int("format_table", "enumeration mismatches", (long)mismatches, 0);
    for (i = 0; i < sizeof known / sizeof known[0]; ++i) {
        check_int("format_table", "qn_format_check(header constant)", qn_format_check(known[i]), QN_OK);
    }
    check_int("format_table", "qn_format_check(0) is format error", qn_format_check(0), QN_ERR_FORMAT);
    check_int("format_table", "qn_format_check(31) is format error", qn_format_check(31), QN_ERR_FORMAT);
    check_int("format_table", "qn_format_check(0x100) rejects high bits", qn_format_check(0x100u), QN_ERR_FORMAT);
    check_int("format_table", "qn_format_check(0xFFFFFFFF) rejects high bits", qn_format_check(0xffffffffu), QN_ERR_FORMAT);
    printf("PASS format_table: 256 values checked, %u valid (spec 94), mismatches=%u\n",
           valid_count, mismatches);
}

static void test_all_formats(void) {
    static const int patterns[] = { PAT_FLAT, PAT_GRADIENT, PAT_NOISE, PAT_DICT, PAT_MIXED };
    uint32_t f;
    unsigned fmts = 0, cases = 0;
    long fail_before = g_fail;
    for (f = 0; f < 256u; ++f) {
        LayoutSpec spec;
        uint32_t w, h;
        unsigned pi;
        if (!arm64_format_spec(f, &spec)) continue;
        fmts++;
        w = spec.requires_even_w ? 32u : 31u;
        h = spec.requires_even_h ? 16u : 17u;
        for (pi = 0; pi < sizeof patterns / sizeof patterns[0]; ++pi) {
            qn_options opt;
            qn_options_default(&opt);
            case_roundtrip("allfmts", f, f, w, h, patterns[pi], &opt, 3u, 5u);
            cases++;
        }
    }
    printf("== group all-formats: formats=%u cases=%u new_failures=%ld\n",
           fmts, cases, g_fail - fail_before);
}

static uint32_t yuv_planar_base(int sampling, int alpha) {
    return 0xC0u | ((uint32_t)sampling << 3) | (alpha ? 0x04u : 0u);
}

static void opt_case(const char *variant, uint32_t fmt, uint32_t w, uint32_t h,
                     int pattern, const qn_options *o) {
    char name[128];
    snprintf(name, sizeof name, "opt/%s", variant);
    case_roundtrip(name, fmt, fmt, w, h, pattern, o, 3u, 5u);
}

static void test_options(void) {
    static const uint32_t rep[] = {
        QN_FMT_RGB24, QN_FMT_BGR24, 0x43u, QN_FMT_RGBA32, QN_FMT_ABGR32, 0x44u,
        QN_FMT_I444, 0xC1u, 0xA0u, QN_FMT_YUV444, QN_FMT_AYUV, 0xC4u,
        QN_FMT_I422, 0xC9u, QN_FMT_NV16, QN_FMT_YUYV, QN_FMT_UYVY, QN_FMT_YVYU, QN_FMT_VYUY,
        QN_FMT_I420, QN_FMT_YV12, QN_FMT_NV12, QN_FMT_NV21, 0x90u, 0x91u,
        QN_FMT_YUVA420, 0xB4u
    };
    static const int raw_skips[] = { 1, 2, 4, 8 };
    static const int slice_rows_list[] = { 8, 16, 32, 64 };
    static const int tag_groups[] = { 16, 32 };
    static const int mixed_patterns[] = { PAT_MIXED, PAT_NOISE, PAT_DICT };
    unsigned fi, k;
    long fail_before = g_fail;
    unsigned cases = 0;
    for (fi = 0; fi < sizeof rep / sizeof rep[0]; ++fi) {
        uint32_t fmt = rep[fi];
        LayoutSpec spec;
        qn_options base, o;
        uint32_t w0, h0, w1, h1;
        if (!arm64_format_spec(fmt, &spec)) {
            failf("options", "bad representative format 0x%02X", (unsigned)fmt);
            g_fail++;
            continue;
        }
        qn_options_default(&base);
        w0 = spec.requires_even_w ? 32u : 31u;
        h0 = spec.requires_even_h ? 16u : 17u;
        w1 = 64u;
        h1 = spec.requires_even_h ? 24u : 25u;
        opt_case("base", fmt, w0, h0, PAT_MIXED, &base); cases++;
        for (k = 0; k < 3u; ++k) {
            uint8_t modes[3] = { QN_DICT_NONE, QN_DICT_DIRECT, QN_DICT_FIFO };
            o = base; o.dict = modes[k];
            opt_case(k == 0 ? "dict-none" : (k == 1 ? "dict-direct" : "dict-fifo"),
                     fmt, w0, h0, PAT_MIXED, &o); cases++;
            opt_case(k == 0 ? "dict-none" : (k == 1 ? "dict-direct" : "dict-fifo"),
                     fmt, w0, h0, PAT_DICT, &o); cases++;
        }
        o = base; o.diff2 = 0;
        for (k = 0; k < 3u; ++k) {
            static const int pats[3] = { PAT_GRADIENT, PAT_MIXED, PAT_NOISE };
            opt_case("diff2-off", fmt, w0, h0, pats[k], &o); cases++;
        }
        for (k = 0; k < sizeof raw_skips / sizeof raw_skips[0]; ++k) {
            o = base; o.raw_skip = (uint8_t)raw_skips[k];
            opt_case("raw-skip", fmt, w0, h0, PAT_NOISE, &o); cases++;
            opt_case("raw-skip", fmt, w0, h0, PAT_MIXED, &o); cases++;
        }
        o = base; o.long_match = 1;
        opt_case("long-match", fmt, w1, h1, PAT_DICT, &o); cases++;
        opt_case("long-match", fmt, w1, h1, PAT_MIXED, &o); cases++;
        for (k = 0; k < sizeof tag_groups / sizeof tag_groups[0]; ++k) {
            o = base; o.tag_group = (uint8_t)tag_groups[k];
            opt_case("tag-group", fmt, w1, h1, PAT_NOISE, &o); cases++;
            opt_case("tag-group", fmt, w1, h1, PAT_MIXED, &o); cases++;
        }
        for (k = 0; k < sizeof slice_rows_list / sizeof slice_rows_list[0]; ++k) {
            o = base; o.slice_rows = (uint8_t)slice_rows_list[k];
            if (slice_rows_list[k] == 64) opt_case("slice-rows", fmt, w0, h0, PAT_MIXED, &o);
            else opt_case("slice-rows", fmt, w1, h1, PAT_MIXED, &o);
            cases++;
        }
        if (spec.model == 0) {
            o = base; o.rgb_transform = 1;
            for (k = 0; k < 3u; ++k) {
                static const int pats[3] = { PAT_MIXED, PAT_NOISE, PAT_DICT };
                opt_case("rgb-transform", fmt, w0, h0, pats[k], &o); cases++;
            }
        }
        if (spec.model == 1 && spec.sampling == 2) {
            int pred;
            for (pred = QN_PRED_UP; pred <= QN_PRED_PAETH; ++pred) {
                o = base; o.pred420 = (uint8_t)pred;
                for (k = 0; k < 3u; ++k) {
                    static const int pats[3] = { PAT_MIXED, PAT_GRADIENT, PAT_DICT };
                    opt_case("pred420", fmt, w1, h1, pats[k], &o); cases++;
                }
                opt_case("pred420", fmt, w1, h1, PAT_NOISE, &o); cases++;
            }
        }
        o = base;
        o.dict = QN_DICT_FIFO;
        o.raw_skip = 2;
        o.long_match = 1;
        o.tag_group = 16;
        o.slice_rows = 8;
        if (spec.model == 0) o.rgb_transform = 1;
        if (spec.model == 1 && spec.sampling == 2) o.pred420 = QN_PRED_PAETH;
        for (k = 0; k < 3u; ++k) {
            opt_case("combo", fmt, w1, h1, mixed_patterns[k], &o); cases++;
        }
    }
    printf("== group options: formats=%u cases=%u new_failures=%ld\n",
           (unsigned)(sizeof rep / sizeof rep[0]), cases, g_fail - fail_before);
}

static uint8_t *encode_canon(const LayoutSpec *spec, const Canon *canon,
                             uint32_t w, uint32_t h, const qn_options *opt,
                             size_t *out_size, size_t *out_bound) {
    Layout lay;
    OwnedBuf src;
    qn_desc ed;
    uint8_t *buf;
    size_t bound, n = 0;
    memset(&src, 0, sizeof src);
    if (!arm64_layout_for_dims(spec, w, h, &lay)) return NULL;
    if (!arm64_owned_alloc(&src, &lay, 3u, 0xA5u)) return NULL;
    arm64_serialize(&lay, canon, src.data, src.stride);
    ed = arm64_make_encode_desc(&src, spec->fmt, w, h, opt);
    bound = qn_encode_bound(&ed);
    if (bound == 0) { arm64_owned_free(&src); return NULL; }
    buf = (uint8_t *)malloc(bound);
    if (!buf) { arm64_owned_free(&src); return NULL; }
    memset(buf, 0xCC, bound);
    if (qn_encode(&ed, buf, bound, &n) != QN_OK) { free(buf); arm64_owned_free(&src); return NULL; }
    arm64_owned_free(&src);
    if (out_size) *out_size = n;
    if (out_bound) *out_bound = bound;
    return buf;
}

static void test_dictionary_modes(void) {
    static const uint32_t fmts[] = {
        QN_FMT_RGB24, QN_FMT_RGBA32, 0x43u, QN_FMT_I420, QN_FMT_NV12,
        QN_FMT_YUYV, QN_FMT_NV16, 0x90u
    };
    static const uint32_t wrap_fmts[] = {
        QN_FMT_RGB24, QN_FMT_I420, QN_FMT_NV12, QN_FMT_YUYV, 0x90u
    };
    unsigned i, m;
    long fail_before = g_fail;
    for (i = 0; i < sizeof fmts / sizeof fmts[0]; ++i) {
        LayoutSpec spec;
        Canon canon;
        size_t sizes[3] = { 0, 0, 0 };
        uint32_t w = 64u, h;
        if (!arm64_format_spec(fmts[i], &spec)) { failf("dict", "bad fmt"); g_fail++; continue; }
        h = spec.requires_even_h ? 16u : 16u;
        if (!arm64_canon_make(&canon, spec.model, spec.sampling, spec.alpha, w, h, PAT_DICT)) {
            failf("dict", "canon_make failed"); g_fail++; continue;
        }
        for (m = 0; m < 3u; ++m) {
            qn_options o;
            qn_options_default(&o);
            o.dict = (uint8_t)m;
            sizes[m] = 0;
            {
                uint8_t *stream = encode_canon(&spec, &canon, w, h, &o, &sizes[m], NULL);
                if (!stream) { failf("dict", "encode failed fmt=0x%02X dict=%u", (unsigned)fmts[i], m); g_fail++; sizes[m] = 0; }
                else free(stream);
            }
            case_roundtrip("dict/pattern", fmts[i], fmts[i], w, h, PAT_DICT, &o, 3u, 5u);
        }
        if (sizes[1] > 0 && sizes[0] > 0) {
            if (sizes[1] < sizes[0]) g_pass++;
            else { failf("dict", "direct(%lu) not smaller than none(%lu) fmt=0x%02X", (unsigned long)sizes[1], (unsigned long)sizes[0], (unsigned)fmts[i]); g_fail++; }
        }
        if (sizes[2] > 0 && sizes[0] > 0) {
            if (sizes[2] < sizes[0]) g_pass++;
            else { failf("dict", "fifo(%lu) not smaller than none(%lu) fmt=0x%02X", (unsigned long)sizes[2], (unsigned long)sizes[0], (unsigned)fmts[i]); g_fail++; }
        }
        printf("dict sizes fmt=0x%02X %ux%u none=%lu direct=%lu fifo=%lu\n", (unsigned)fmts[i], (unsigned)w, (unsigned)h, (unsigned long)sizes[0], (unsigned long)sizes[1], (unsigned long)sizes[2]);
        arm64_canon_free(&canon);
    }
    for (i = 0; i < sizeof wrap_fmts / sizeof wrap_fmts[0]; ++i) {
        LayoutSpec spec;
        qn_options o;
        uint32_t w = 1280u, h;
        if (!arm64_format_spec(wrap_fmts[i], &spec)) { failf("dict/wrap", "bad fmt"); g_fail++; continue; }
        h = spec.requires_even_h ? 4u : 3u;
        for (m = 1; m <= 2u; ++m) {
            qn_options_default(&o);
            o.dict = (uint8_t)m;
            case_roundtrip(m == 1 ? "dict/wrap-direct" : "dict/wrap-fifo",
                           wrap_fmts[i], wrap_fmts[i], w, h, PAT_WRAP, &o, 3u, 5u);
        }
    }
    printf("== group dictionary-modes: new_failures=%ld\n", g_fail - fail_before);
}

static void test_cross_layout(void) {
    uint32_t f;
    unsigned cases = 0;
    long fail_before = g_fail;
    for (f = 0; f < 256u; ++f) {
        LayoutSpec spec;
        qn_options opt;
        qn_options_default(&opt);
        if (!arm64_format_spec(f, &spec)) continue;
        if (spec.model == 0) {
            uint32_t base = spec.alpha ? QN_FMT_RGBA32 : QN_FMT_RGB24;
            case_roundtrip("cross/rgb-src-to-base", f, base, 31u, 17u, PAT_MIXED, &opt, 3u, 2u);
            case_roundtrip("cross/rgb-base-to-src", base, f, 31u, 17u, PAT_MIXED, &opt, 2u, 3u);
            cases += 2u;
        } else {
            uint32_t base = yuv_planar_base(spec.sampling, spec.alpha);
            uint32_t w = spec.requires_even_w ? 32u : 31u;
            uint32_t h = spec.requires_even_h ? 16u : 17u;
            case_roundtrip("cross/yuv-src-to-base", f, base, w, h, PAT_MIXED, &opt, 3u, 2u);
            case_roundtrip("cross/yuv-base-to-src", base, f, w, h, PAT_MIXED, &opt, 2u, 3u);
            cases += 2u;
            if (!spec.requires_even_w && !spec.requires_even_h) {
                case_roundtrip("cross/yuv-odd-src-to-base", f, base, 31u, 17u, PAT_MIXED, &opt, 5u, 1u);
                case_roundtrip("cross/yuv-odd-base-to-src", base, f, 31u, 17u, PAT_MIXED, &opt, 1u, 5u);
                cases += 2u;
            }
        }
    }
    printf("== group cross-layout: cases=%u new_failures=%ld\n", cases, g_fail - fail_before);
}

static uint8_t *read_whole_file(const char *path, size_t *size_out) {
    FILE *fp = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    size_t n;
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    sz = ftell(fp);
    if (sz < 0) { fclose(fp); return NULL; }
    rewind(fp);
    buf = (uint8_t *)malloc((size_t)sz ? (size_t)sz : 1u);
    if (!buf) { fclose(fp); return NULL; }
    n = fread(buf, 1, (size_t)sz, fp);
    fclose(fp);
    if (n != (size_t)sz) { free(buf); return NULL; }
    *size_out = (size_t)sz;
    return buf;
}

/* 读取真实图像原始布局文件，编码后解码回同布局并整幅 memcmp。 */
static void run_real_case(const char *tag, const char *path, uint32_t fmt,
                          uint32_t w, uint32_t h) {
    LayoutSpec spec;
    Layout lay;
    OwnedBuf src, dst;
    qn_options opt;
    qn_desc ed, dd;
    uint8_t *file = NULL;
    uint8_t *stream = NULL;
    size_t fsize = 0, total = 0, len = 0, bound;
    uint64_t fnv;
    int err, p, ok = 1;
    char scope[200];
    memset(&src, 0, sizeof src);
    memset(&dst, 0, sizeof dst);
    snprintf(scope, sizeof scope, "full/real/%s", tag);
    if (!arm64_format_spec(fmt, &spec) || !arm64_layout_for_dims(&spec, w, h, &lay)) {
        failf(scope, "bad layout request fmt=0x%02X %ux%u", (unsigned)fmt, (unsigned)w, (unsigned)h);
        g_fail++;
        return;
    }
    for (p = 0; p < lay.nplanes; ++p) total += (size_t)lay.plane[p].row_bytes * lay.plane[p].height;
    file = read_whole_file(path, &fsize);
    if (!file) {
        printf("SKIP %s (missing %s)\n", scope, path);
        g_skip++;
        return;
    }
    if (fsize != total) {
        failf(scope, "file size %lu != expected layout bytes %lu", (unsigned long)fsize, (unsigned long)total);
        g_fail++;
        free(file);
        return;
    }
    if (!arm64_owned_alloc(&src, &lay, 0u, 0) || !arm64_owned_alloc(&dst, &lay, 0u, 0x5Au)) {
        failf(scope, "owned_alloc failed");
        g_fail++;
        free(file);
        return;
    }
    {
        size_t off = 0;
        for (p = 0; p < lay.nplanes; ++p) {
            size_t n = (size_t)lay.plane[p].row_bytes * lay.plane[p].height;
            memcpy(src.data[p], file + off, n);
            off += n;
        }
    }
    free(file);
    qn_options_default(&opt);
    ed = arm64_make_encode_desc(&src, fmt, w, h, &opt);
    bound = qn_encode_bound(&ed);
    if (bound == 0) { failf(scope, "qn_encode_bound=0"); g_fail++; ok = 0; goto done; }
    stream = (uint8_t *)malloc(bound);
    if (!stream) { failf(scope, "malloc failed"); g_fail++; ok = 0; goto done; }
    err = qn_encode(&ed, stream, bound, &len);
    if (err != QN_OK) { failf(scope, "qn_encode=%d (%s)", err, qn_error_str(err)); g_fail++; ok = 0; goto done; }
    dd = arm64_make_decode_desc(&dst, fmt, w, h, 0, &opt);
    err = qn_decode(stream, len, &dd, NULL);
    if (err != QN_OK) { failf(scope, "qn_decode=%d (%s)", err, qn_error_str(err)); g_fail++; ok = 0; goto done; }
    for (p = 0; p < lay.nplanes; ++p) {
        if (memcmp(dst.data[p], src.data[p], dst.cap[p]) != 0) {
            size_t k;
            for (k = 0; k < dst.cap[p]; ++k) if (dst.data[p][k] != src.data[p][k]) break;
            failf(scope, "whole-image plane %d differs at byte %lu: got 0x%02X want 0x%02X",
                  p, (unsigned long)k,
                  k < dst.cap[p] ? (unsigned)dst.data[p][k] : 0u,
                  k < src.cap[p] ? (unsigned)src.data[p][k] : 0u);
            g_fail++;
            ok = 0;
        }
    }
    fnv = arm64_fnv64(src.data[0], src.cap[0]);
    for (p = 1; p < lay.nplanes; ++p) fnv = arm64_fnv64(src.data[p], src.cap[p]) ^ (fnv * 1099511628211ULL + (uint64_t)p);
    if (ok) {
        printf("PASS %s fmt=0x%02X %ux%u raw_bytes=%lu compressed=%lu bound=%lu fnv=%016llx\n",
               scope, (unsigned)fmt, (unsigned)w, (unsigned)h, (unsigned long)total,
               (unsigned long)len, (unsigned long)bound, (unsigned long long)fnv);
        g_pass++;
    } else {
        printf("FAIL %s fmt=0x%02X %ux%u\n", scope, (unsigned)fmt, (unsigned)w, (unsigned)h);
    }
done:
    free(stream);
    arm64_owned_free(&src);
    arm64_owned_free(&dst);
}

static void test_full_images(const char *real_dir) {
    qn_options opt;
    long fail_before = g_fail;
    qn_options_default(&opt);
    /* 1) 合成整幅 RGBA 257x129（奇数宽高），整幅比较并跨布局到 planar RGBA(0x44)。 */
    {
        LayoutSpec spec, plan;
        Canon canon;
        uint8_t *stream;
        size_t len = 0, bound = 0;
        int ok0, ok1, ok2;
        memset(&canon, 0, sizeof canon);
        if (!arm64_format_spec(QN_FMT_RGBA32, &spec) ||
            !arm64_format_spec(0x44u, &plan) ||
            !arm64_canon_make(&canon, 0, 0, 1, 257u, 129u, PAT_MIXED)) {
            failf("full/synthetic-rgba32", "setup failed"); g_fail++;
        } else {
            stream = encode_canon(&spec, &canon, 257u, 129u, &opt, &len, &bound);
            if (!stream) { failf("full/synthetic-rgba32", "encode failed"); g_fail++; }
            else {
                ok0 = decode_expect("full/synthetic-rgba32", stream, len, QN_FMT_RGBA32, 257u, 129u, &spec, &canon, 7u, 0, 0);
                ok1 = decode_expect("full/synthetic-rgba32", stream, len, QN_FMT_RGBA32, 257u, 129u, &spec, &canon, 3u, 1, 1);
                ok2 = decode_expect("full/synthetic-rgba32", stream, len, 0x44u, 257u, 129u, &plan, &canon, 5u, 0, 0);
                if (ok0 && ok1 && ok2) {
                    printf("PASS full/synthetic-rgba32 257x129 PAT_MIXED whole-plane memcmp (packed RGBA32, planar 0x44, swar 0/1) compressed=%lu bound=%lu y-fnv=%016llx\n",
                           (unsigned long)len, (unsigned long)bound,
                           (unsigned long long)arm64_fnv64(canon.p[0], (size_t)257u * 129u));
                    g_pass++;
                } else {
                    printf("FAIL full/synthetic-rgba32 257x129\n");
                }
                free(stream);
            }
        }
        arm64_canon_free(&canon);
    }
    /* 2) 合成整幅 I420 257x129（奇数尺寸），整幅比较并跨布局到 NV12 / YV12。 */
    {
        LayoutSpec spec, nv, yv;
        Canon canon;
        uint8_t *stream;
        size_t len = 0, bound = 0;
        int ok0, ok1, ok2;
        memset(&canon, 0, sizeof canon);
        if (!arm64_format_spec(QN_FMT_I420, &spec) ||
            !arm64_format_spec(QN_FMT_NV12, &nv) ||
            !arm64_format_spec(QN_FMT_YV12, &yv) ||
            !arm64_canon_make(&canon, 1, 2, 0, 257u, 129u, PAT_MIXED)) {
            failf("full/synthetic-i420", "setup failed"); g_fail++;
        } else {
            stream = encode_canon(&spec, &canon, 257u, 129u, &opt, &len, &bound);
            if (!stream) { failf("full/synthetic-i420", "encode failed"); g_fail++; }
            else {
                ok0 = decode_expect("full/synthetic-i420", stream, len, QN_FMT_I420, 257u, 129u, &spec, &canon, 5u, 0, 0);
                ok1 = decode_expect("full/synthetic-i420", stream, len, QN_FMT_NV12, 257u, 129u, &nv, &canon, 3u, 1, 1);
                ok2 = decode_expect("full/synthetic-i420", stream, len, QN_FMT_YV12, 257u, 129u, &yv, &canon, 2u, 0, 0);
                if (ok0 && ok1 && ok2) {
                    printf("PASS full/synthetic-i420 257x129 PAT_MIXED whole-plane memcmp (I420, NV12, YV12, swar 0/1) compressed=%lu bound=%lu y-fnv=%016llx\n",
                           (unsigned long)len, (unsigned long)bound,
                           (unsigned long long)arm64_fnv64(canon.p[0], (size_t)257u * 129u));
                    g_pass++;
                } else {
                    printf("FAIL full/synthetic-i420 257x129\n");
                }
                free(stream);
            }
        }
        arm64_canon_free(&canon);
    }
    /* 3) 高选项密度整幅图：RGBA32 129x75，FIFO+transform+raw_skip+long_match+tag_group+slice。 */
    {
        LayoutSpec spec;
        Canon canon;
        qn_options co = opt;
        uint8_t *stream;
        size_t len = 0, bound = 0;
        int ok0, ok1, ok2;
        memset(&canon, 0, sizeof canon);
        co.dict = QN_DICT_FIFO; co.raw_skip = 2; co.long_match = 1; co.tag_group = 16;
        co.slice_rows = 16; co.rgb_transform = 1;
        if (!arm64_format_spec(QN_FMT_RGBA32, &spec) ||
            !arm64_canon_make(&canon, 0, 0, 1, 129u, 75u, PAT_MIXED)) {
            failf("full/combo-rgba32", "setup failed"); g_fail++;
        } else {
            stream = encode_canon(&spec, &canon, 129u, 75u, &co, &len, &bound);
            if (!stream) { failf("full/combo-rgba32", "encode failed"); g_fail++; }
            else {
                ok0 = decode_expect("full/combo-rgba32", stream, len, QN_FMT_RGBA32, 129u, 75u, &spec, &canon, 3u, 0, 0);
                ok1 = decode_expect("full/combo-rgba32", stream, len, QN_FMT_RGBA32, 129u, 75u, &spec, &canon, 5u, 0, 1);
                ok2 = verify_slices("full/combo-rgba32", stream, len, QN_FMT_RGBA32, 129u, 75u, &spec, &canon, &co, 2u);
                if (ok0 && ok1 && ok2) {
                    printf("PASS full/combo-rgba32 129x75 FIFO/raw_skip=2/long_match/tag_group=16/slice=16/transform compressed=%lu bound=%lu\n",
                           (unsigned long)len, (unsigned long)bound);
                    g_pass++;
                } else {
                    printf("FAIL full/combo-rgba32 129x75\n");
                }
                free(stream);
            }
        }
        arm64_canon_free(&canon);
    }
    /* 4) 高选项密度整幅图：I420 129x75（奇数尺寸），PAETH 下行预测 + Slice + Tag 组。 */
    {
        LayoutSpec spec;
        Canon canon;
        qn_options co = opt;
        uint8_t *stream;
        size_t len = 0, bound = 0;
        int ok0, ok1, ok2;
        memset(&canon, 0, sizeof canon);
        co.dict = QN_DICT_FIFO; co.raw_skip = 2; co.long_match = 1; co.tag_group = 16;
        co.slice_rows = 16; co.pred420 = QN_PRED_PAETH;
        if (!arm64_format_spec(QN_FMT_I420, &spec) ||
            !arm64_canon_make(&canon, 1, 2, 0, 129u, 75u, PAT_MIXED)) {
            failf("full/combo-i420", "setup failed"); g_fail++;
        } else {
            stream = encode_canon(&spec, &canon, 129u, 75u, &co, &len, &bound);
            if (!stream) { failf("full/combo-i420", "encode failed"); g_fail++; }
            else {
                ok0 = decode_expect("full/combo-i420", stream, len, QN_FMT_I420, 129u, 75u, &spec, &canon, 3u, 0, 0);
                ok1 = decode_expect("full/combo-i420", stream, len, QN_FMT_I420, 129u, 75u, &spec, &canon, 5u, 0, 1);
                ok2 = verify_slices("full/combo-i420", stream, len, QN_FMT_I420, 129u, 75u, &spec, &canon, &co, 2u);
                if (ok0 && ok1 && ok2) {
                    printf("PASS full/combo-i420 129x75 FIFO/raw_skip=2/long_match/tag_group=16/slice=16/PAETH compressed=%lu bound=%lu\n",
                           (unsigned long)len, (unsigned long)bound);
                    g_pass++;
                } else {
                    printf("FAIL full/combo-i420 129x75\n");
                }
                free(stream);
            }
        }
        arm64_canon_free(&canon);
    }
    /* 5) 真实图像全套件（只读 bin/qoi-next-research/data/real；缺文件则 SKIP）。 */
    if (real_dir && real_dir[0]) {
        char path[1024];
        snprintf(path, sizeof path, "%s/win_img50_rgb24.raw", real_dir);
        run_real_case("win_img50-rgb24-280x175", path, QN_FMT_RGB24, 280u, 175u);
        snprintf(path, sizeof path, "%s/win_img50_i420.raw", real_dir);
        run_real_case("win_img50-i420-280x175", path, QN_FMT_I420, 280u, 175u);
        snprintf(path, sizeof path, "%s/win_img50_nv12.raw", real_dir);
        run_real_case("win_img50-nv12-280x175", path, QN_FMT_NV12, 280u, 175u);
    } else {
        printf("SKIP full/real/* (no real image directory argument)\n");
        g_skip += 3;
    }
    printf("== group full-images: new_failures=%ld\n", g_fail - fail_before);
}

int main(int argc, char **argv) {
    const char *real_dir = argc > 1 ? argv[1] : NULL;
    test_api_defaults();
    test_format_table();
    test_all_formats();
    test_cross_layout();
    test_options();
    test_dictionary_modes();
    test_full_images(real_dir);
    printf("SUMMARY pass=%ld fail=%ld skip=%ld\n", g_pass, g_fail, g_skip);
    return g_fail == 0 ? 0 : 1;
}
