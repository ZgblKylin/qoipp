/* wide16 verification runner: independent manifest reader + perf14 plugin ABI loader.
 *
 * Usage (from worktree root):
 *   wide_runner --manifest research/qoi-next/wide16/manifests/<layout>.tsv \
 *               --plugin bin/qoi-next-research/build-wide16/plugins/<a>.so:<label> \
 *               --plugin bin/qoi-next-research/build-wide16/plugins/<b>.so:<label> \
 *               --out research/qoi-next/wide16/results/raw/verify_<layout>.tsv
 *
 * Supports rgb24/rgba32/i420/yuva420p directly. nv12 is converted losslessly to
 * i420 and nv12a to yuva420p before encoding; decode output is converted back and
 * compared byte-for-byte with the original raw file. Both codecs therefore see
 * the same converted planar input. This runner is verification-only (no timing).
 */
#define _POSIX_C_SOURCE 200809L
#include <dlfcn.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "perf_plugin.h"

enum {
    LAYOUT_RGB24 = 0, LAYOUT_RGBA32 = 1, LAYOUT_I420 = 2,
    LAYOUT_YUVA420P = 3, LAYOUT_NV12 = 4, LAYOUT_NV12A = 5
};
static const char *kLayoutNames[] = {"rgb24", "rgba32", "i420", "yuva420p", "nv12", "nv12a"};

typedef int (*EncodeFn)(const uint8_t *, size_t, uint32_t, uint32_t, int, void **, size_t *);
typedef int (*DecodeFn)(const uint8_t *, size_t, uint32_t, uint32_t, int, size_t, void **, size_t *);
typedef void (*FreeFn)(void *);
typedef int (*MaskFn)(void);
typedef const char *(*StrFn)(void);

typedef struct {
    char *path;
    char *label;
    void *handle;
    EncodeFn encode;
    DecodeFn decode;
    FreeFn free_fn;
    MaskFn mask_fn;
    int mask;
    const char *pname;
} Plugin;

static int layout_from_name(const char *s) {
    int i;
    for (i = 0; i < 6; ++i) if (strcmp(s, kLayoutNames[i]) == 0) return i;
    return -1;
}
static int codec_fmt_for_layout(int layout) {
    switch (layout) {
        case LAYOUT_RGB24: return P14_FMT_RGB24;
        case LAYOUT_RGBA32: return P14_FMT_RGBA32;
        case LAYOUT_I420: case LAYOUT_NV12: return P14_FMT_I420;
        case LAYOUT_YUVA420P: case LAYOUT_NV12A: return P14_FMT_YUVA420P;
        default: return -1;
    }
}
static size_t yuv_layout_size(uint32_t w, uint32_t h, int with_alpha) {
    size_t cw = ((size_t)w + 1u) / 2u, ch = ((size_t)h + 1u) / 2u;
    size_t y = (size_t)w * (size_t)h;
    size_t n = y + 2u * cw * ch;
    if (with_alpha) n += y;
    return n;
}
static size_t layout_size(int layout, uint32_t w, uint32_t h) {
    size_t y = (size_t)w * (size_t)h;
    switch (layout) {
        case LAYOUT_RGB24: return y * 3u;
        case LAYOUT_RGBA32: return y * 4u;
        case LAYOUT_I420: case LAYOUT_NV12: return yuv_layout_size(w, h, 0);
        case LAYOUT_YUVA420P: case LAYOUT_NV12A: return yuv_layout_size(w, h, 1);
        default: return 0;
    }
}
static void nv12_to_i420(const uint8_t *src, uint32_t w, uint32_t h, uint8_t *dst) {
    size_t y = (size_t)w * (size_t)h;
    size_t c = (((size_t)w + 1u) / 2u) * (((size_t)h + 1u) / 2u);
    size_t i;
    const uint8_t *uv = src + y;
    memcpy(dst, src, y);
    for (i = 0; i < c; ++i) {
        dst[y + i] = uv[2u * i];
        dst[y + c + i] = uv[2u * i + 1u];
    }
}
static void i420_to_nv12(const uint8_t *src, uint32_t w, uint32_t h, uint8_t *dst) {
    size_t y = (size_t)w * (size_t)h;
    size_t c = (((size_t)w + 1u) / 2u) * (((size_t)h + 1u) / 2u);
    size_t i;
    uint8_t *uv = dst + y;
    memcpy(dst, src, y);
    for (i = 0; i < c; ++i) {
        uv[2u * i] = src[y + i];
        uv[2u * i + 1u] = src[y + c + i];
    }
}
static void nv12a_to_yuva(const uint8_t *src, uint32_t w, uint32_t h, uint8_t *dst) {
    size_t y = (size_t)w * (size_t)h;
    size_t i420 = yuv_layout_size(w, h, 0);
    nv12_to_i420(src, w, h, dst);
    memcpy(dst + i420, src + i420, y);
}
static void yuva_to_nv12a(const uint8_t *src, uint32_t w, uint32_t h, uint8_t *dst) {
    size_t y = (size_t)w * (size_t)h;
    size_t i420 = yuv_layout_size(w, h, 0);
    i420_to_nv12(src, w, h, dst);
    memcpy(dst + i420, src + i420, y);
}
static int split_tab(char *line, char **fields, int max_fields) {
    int n = 0;
    char *p = line;
    if (!line) return 0;
    for (;;) {
        if (n >= max_fields) return -1;
        fields[n++] = p;
        {
            char *t = strchr(p, '\t');
            if (!t) break;
            *t = '\0';
            p = t + 1;
        }
    }
    {
        char *last = fields[n - 1];
        size_t len = strlen(last);
        while (len > 0 && (last[len - 1] == '\n' || last[len - 1] == '\r')) last[--len] = '\0';
    }
    return n;
}
static int find_col(char **fields, int n, const char *name) {
    int i;
    for (i = 0; i < n; ++i) if (strcmp(fields[i], name) == 0) return i;
    return -1;
}
static int parse_u64(const char *s, uint64_t *out, uint64_t maxv) {
    char *end = NULL;
    unsigned long long v;
    if (!s || !*s) return 0;
    errno = 0;
    v = strtoull(s, &end, 10);
    if (errno != 0 || end == s || *end != '\0' || (uint64_t)v > maxv) return 0;
    *out = (uint64_t)v;
    return 1;
}
static char *xstrdup(const char *s) {
    size_t n = strlen(s) + 1u;
    char *p = (char *)malloc(n);
    if (!p) { fprintf(stderr, "out of memory\n"); exit(2); }
    memcpy(p, s, n);
    return p;
}
static void load_plugin(const char *spec, Plugin *p) {
    const char *colon = strchr(spec, ':');
    size_t plen;
    if (!colon || colon == spec || !colon[1]) {
        fprintf(stderr, "--plugin expects PATH:LABEL, got %s\n", spec);
        exit(2);
    }
    plen = (size_t)(colon - spec);
    p->path = (char *)malloc(plen + 1u);
    if (!p->path) exit(2);
    memcpy(p->path, spec, plen);
    p->path[plen] = '\0';
    p->label = xstrdup(colon + 1);
    p->handle = dlopen(p->path, RTLD_NOW | RTLD_LOCAL);
    if (!p->handle) {
        fprintf(stderr, "dlopen %s failed: %s\n", p->path, dlerror());
        exit(2);
    }
    {
        void *sym;
        sym = dlsym(p->handle, "p14_mask");
        memcpy(&p->mask_fn, &sym, sizeof(p->mask_fn));
        sym = dlsym(p->handle, "p14_encode");
        memcpy(&p->encode, &sym, sizeof(p->encode));
        sym = dlsym(p->handle, "p14_decode");
        memcpy(&p->decode, &sym, sizeof(p->decode));
        sym = dlsym(p->handle, "p14_free");
        memcpy(&p->free_fn, &sym, sizeof(p->free_fn));
    }
    {
        StrFn name_fn = NULL;
        void *sym = dlsym(p->handle, "p14_name");
        memcpy(&name_fn, &sym, sizeof(name_fn));
        p->pname = name_fn ? name_fn() : p->label;
    }
    if (!p->mask_fn || !p->encode || !p->decode || !p->free_fn) {
        fprintf(stderr, "plugin %s missing required p14_* symbols\n", p->path);
        exit(2);
    }
    p->mask = p->mask_fn();
}
static uint8_t *read_raw(const char *path, size_t expected, size_t *actual_out) {
    struct stat st;
    FILE *f;
    uint8_t *buf;
    size_t got;
    if (stat(path, &st) != 0) {
        fprintf(stderr, "stat failed %s: %s\n", path, strerror(errno));
        return NULL;
    }
    if (!S_ISREG(st.st_mode)) {
        fprintf(stderr, "not a regular file: %s\n", path);
        return NULL;
    }
    *actual_out = (size_t)st.st_size;
    if ((size_t)st.st_size != expected) return NULL;
    f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "open failed %s: %s\n", path, strerror(errno));
        return NULL;
    }
    buf = (uint8_t *)malloc(expected ? expected : 1u);
    if (!buf) { fclose(f); fprintf(stderr, "out of memory reading %s\n", path); exit(2); }
    got = fread(buf, 1, expected, f);
    if (got != expected) {
        fprintf(stderr, "short read %s: %zu/%zu\n", path, got, expected);
        free(buf); fclose(f); return NULL;
    }
    fclose(f);
    return buf;
}
static void sanitize_field(char *dst, size_t cap, const char *src) {
    size_t i = 0;
    if (!src) src = "";
    while (*src && i + 1u < cap) {
        char c = *src++;
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        dst[i++] = c;
    }
    dst[i] = '\0';
}

int main(int argc, char **argv) {
    const char *manifest_path = NULL, *out_path = NULL;
    long limit = -1;
    size_t progress_every = 25;
    Plugin *plugins = NULL;
    size_t nplugins = 0, cap_plugins = 0, pi;
    FILE *mf = NULL, *of = NULL;
    char *line = NULL;
    size_t linecap = 0;
    ssize_t linelen;
    int header_fields_n = 0;
    char *hfields[32];
    int c_id = -1, c_layout = -1, c_category = -1, c_group = -1, c_prov = -1;
    int c_width = -1, c_height = -1, c_path = -1, c_bytes = -1;
    int layout = -1, codec_fmt = -1;
    unsigned long long *stream_sums = NULL;
    unsigned long long total_raw_bytes = 0, total_items = 0, total_failures = 0;
    int argi;
    time_t t_start = time(NULL);

    for (argi = 1; argi < argc; ++argi) {
        const char *a = argv[argi];
        const char *v = (argi + 1 < argc) ? argv[argi + 1] : NULL;
        if (strcmp(a, "--manifest") == 0 && v) { manifest_path = v; ++argi; }
        else if (strcmp(a, "--out") == 0 && v) { out_path = v; ++argi; }
        else if (strcmp(a, "--plugin") == 0 && v) {
            if (nplugins == cap_plugins) {
                cap_plugins = cap_plugins ? cap_plugins * 2u : 4u;
                plugins = (Plugin *)realloc(plugins, cap_plugins * sizeof(Plugin));
                if (!plugins) { fprintf(stderr, "out of memory\n"); return 2; }
            }
            memset(&plugins[nplugins], 0, sizeof(Plugin));
            load_plugin(v, &plugins[nplugins]);
            ++nplugins;
            ++argi;
        }
        else if (strcmp(a, "--limit") == 0 && v) { limit = strtol(v, NULL, 10); ++argi; }
        else if (strcmp(a, "--progress-every") == 0 && v) { progress_every = (size_t)strtoul(v, NULL, 10); ++argi; }
        else if (strcmp(a, "--help") == 0) {
            printf("usage: wide_runner --manifest TSV --plugin PATH:LABEL [...] --out TSV [--limit N] [--progress-every N]\n");
            return 0;
        } else {
            fprintf(stderr, "unknown argument or missing value: %s\n", a);
            return 2;
        }
    }
    if (!manifest_path || !out_path || nplugins == 0) {
        fprintf(stderr, "need --manifest --plugin --out\n");
        return 2;
    }
    for (pi = 0; pi < nplugins; ++pi) {
        size_t pj;
        for (pj = 0; pj < pi; ++pj) {
            if (strcmp(plugins[pj].label, plugins[pi].label) == 0) {
                fprintf(stderr, "duplicate plugin label %s\n", plugins[pi].label);
                return 2;
            }
        }
    }
    mf = fopen(manifest_path, "r");
    if (!mf) { fprintf(stderr, "cannot open manifest %s: %s\n", manifest_path, strerror(errno)); return 2; }
    linelen = getline(&line, &linecap, mf);
    if (linelen <= 0) { fprintf(stderr, "empty manifest %s\n", manifest_path); return 2; }
    header_fields_n = split_tab(line, hfields, 32);
    if (header_fields_n <= 0) { fprintf(stderr, "bad manifest header\n"); return 2; }
    c_id = find_col(hfields, header_fields_n, "id");
    c_layout = find_col(hfields, header_fields_n, "layout");
    c_category = find_col(hfields, header_fields_n, "category");
    c_group = find_col(hfields, header_fields_n, "group");
    c_prov = find_col(hfields, header_fields_n, "provenance");
    c_width = find_col(hfields, header_fields_n, "width");
    c_height = find_col(hfields, header_fields_n, "height");
    c_path = find_col(hfields, header_fields_n, "raw_path");
    c_bytes = find_col(hfields, header_fields_n, "raw_bytes");
    if (c_id < 0 || c_layout < 0 || c_category < 0 || c_width < 0 || c_height < 0 || c_path < 0 || c_bytes < 0) {
        fprintf(stderr, "manifest header missing required columns (id/layout/category/width/height/raw_path/raw_bytes)\n");
        return 2;
    }
    of = fopen(out_path, "w");
    if (!of) { fprintf(stderr, "cannot open output %s: %s\n", out_path, strerror(errno)); return 2; }
    if (fprintf(of, "layout\tid\tcategory\tgroup\tprovenance\twidth\theight\traw_bytes\tcodec_format\tplugin_label\tplugin_name\tstream_bytes\tencode_rc\tdecode_rc\tdecoded_bytes\tcodec_roundtrip_ok\troundtrip_ok\tconversion_ok\terror\n") < 0) {
        fprintf(stderr, "output write failed\n"); return 2;
    }
    stream_sums = (unsigned long long *)calloc(nplugins, sizeof(unsigned long long));
    if (!stream_sums) { fprintf(stderr, "out of memory\n"); return 2; }

    while ((linelen = getline(&line, &linecap, mf)) > 0) {
        char *f[32];
        int nf = split_tab(line, f, 32);
        char *id, *lay_s, *cat, *grp = (char *)"", *prov = (char *)"", *path;
        uint64_t w64 = 0, h64 = 0, b64 = 0;
        uint32_t w, h;
        size_t raw_bytes, expect_size, conv_size;
        uint8_t *raw = NULL, *conv = NULL, *back = NULL;
        int conv_ok = 1;
        size_t actual_size = 0;
        size_t item_failures = 0;

        if (nf <= 0 || nf <= c_id || nf <= c_layout || nf <= c_category || nf <= c_width ||
            nf <= c_height || nf <= c_path || nf <= c_bytes) {
            fprintf(stderr, "bad manifest row at item %llu\n", total_items + 1u);
            return 2;
        }
        if (limit >= 0 && (long)total_items >= limit) break;
        id = f[c_id]; lay_s = f[c_layout]; cat = f[c_category];
        if (c_group >= 0 && c_group < nf) grp = f[c_group];
        if (c_prov >= 0 && c_prov < nf) prov = f[c_prov];
        path = f[c_path];
        if (!parse_u64(f[c_width], &w64, UINT32_MAX) || !parse_u64(f[c_height], &h64, UINT32_MAX) ||
            !parse_u64(f[c_bytes], &b64, SIZE_MAX)) {
            fprintf(stderr, "bad numeric field in manifest row id=%s\n", id);
            return 2;
        }
        w = (uint32_t)w64; h = (uint32_t)h64; raw_bytes = (size_t)b64;
        if (layout < 0) {
            layout = layout_from_name(lay_s);
            if (layout < 0) { fprintf(stderr, "unsupported layout %s\n", lay_s); return 2; }
            codec_fmt = codec_fmt_for_layout(layout);
            for (pi = 0; pi < nplugins; ++pi) {
                if (!(plugins[pi].mask & (1 << codec_fmt)) || !(plugins[pi].mask & (1 << (codec_fmt + 4)))) {
                    fprintf(stderr, "plugin %s (%s) lacks encode/decode for %s\n",
                            plugins[pi].label, plugins[pi].pname, kLayoutNames[layout]);
                    return 3;
                }
            }
        } else if (strcmp(lay_s, kLayoutNames[layout]) != 0) {
            fprintf(stderr, "mixed layouts in manifest: %s vs %s\n", lay_s, kLayoutNames[layout]);
            return 2;
        }
        if (layout_from_name(lay_s) != layout) { fprintf(stderr, "bad layout %s\n", lay_s); return 2; }
        expect_size = layout_size(layout, w, h);
        if (expect_size != raw_bytes) {
            fprintf(stderr, "manifest raw_bytes mismatch id=%s: %zu vs expected %zu for %ux%u %s\n",
                    id, raw_bytes, expect_size, w, h, lay_s);
            return 2;
        }
        raw = read_raw(path, raw_bytes, &actual_size);
        if (!raw) {
            fprintf(stderr, "raw read/size failed %s (expected %zu)\n", path, raw_bytes);
            return 2;
        }
        if (layout == LAYOUT_NV12 || layout == LAYOUT_NV12A) {
            conv_size = layout_size(codec_fmt == P14_FMT_I420 ? LAYOUT_I420 : LAYOUT_YUVA420P, w, h);
            conv = (uint8_t *)malloc(conv_size ? conv_size : 1u);
            back = (uint8_t *)malloc(raw_bytes ? raw_bytes : 1u);
            if (!conv || !back) { fprintf(stderr, "out of memory\n"); return 2; }
            if (layout == LAYOUT_NV12) {
                nv12_to_i420(raw, w, h, conv);
                i420_to_nv12(conv, w, h, back);
            } else {
                nv12a_to_yuva(raw, w, h, conv);
                yuva_to_nv12a(conv, w, h, back);
            }
            conv_ok = (memcmp(back, raw, raw_bytes) == 0);
        } else {
            conv = raw;
            conv_size = raw_bytes;
            conv_ok = 1;
        }

        for (pi = 0; pi < nplugins; ++pi) {
            Plugin *p = &plugins[pi];
            void *out = NULL, *dec = NULL;
            size_t sn = 0, dn = 0;
            int erc = -1, drc = -1;
            int codec_rt_ok = 0, raw_rt_ok = 0;
            char err[128];
            char cat_s[256], grp_s[256], prov_s[256], lab_s[128], pname_s[128];
            err[0] = '\0';
            if (conv_ok) {
                erc = p->encode(conv, conv_size, w, h, codec_fmt, &out, &sn);
                if (erc == 0 && out && sn > 0) {
                    drc = p->decode(out, sn, w, h, codec_fmt, conv_size, &dec, &dn);
                    if (drc == 0 && dec && dn == conv_size) {
                        codec_rt_ok = (memcmp(dec, conv, conv_size) == 0);
                        if (codec_rt_ok) {
                            if (layout == LAYOUT_NV12 || layout == LAYOUT_NV12A) {
                                if (layout == LAYOUT_NV12) i420_to_nv12((const uint8_t *)dec, w, h, back);
                                else yuva_to_nv12a((const uint8_t *)dec, w, h, back);
                                raw_rt_ok = (memcmp(back, raw, raw_bytes) == 0);
                            } else {
                                raw_rt_ok = (memcmp(dec, raw, raw_bytes) == 0);
                            }
                        }
                    } else {
                        snprintf(err, sizeof err, "decode_failed rc=%d dn=%zu expected=%zu", drc, dn, conv_size);
                    }
                } else {
                    snprintf(err, sizeof err, "encode_failed rc=%d sn=%zu", erc, sn);
                }
            } else {
                snprintf(err, sizeof err, "layout_conversion_not_invertible");
            }
            if (erc == 0 && sn > 0) stream_sums[pi] += (unsigned long long)sn;
            if (!(erc == 0 && drc == 0 && codec_rt_ok && raw_rt_ok && conv_ok)) {
                ++item_failures;
                if (err[0] == '\0') {
                    if (!codec_rt_ok) snprintf(err, sizeof err, "codec_roundtrip_mismatch");
                    else if (!raw_rt_ok) snprintf(err, sizeof err, "raw_layout_roundtrip_mismatch");
                    else if (!conv_ok) snprintf(err, sizeof err, "layout_conversion_not_invertible");
                }
                fprintf(stderr, "FAIL layout=%s id=%s label=%s codec_fmt=%s stream_bytes=%zu err=%s\n",
                        lay_s, id, p->label, kLayoutNames[layout], sn, err);
            }
            sanitize_field(cat_s, sizeof cat_s, cat);
            sanitize_field(grp_s, sizeof grp_s, grp);
            sanitize_field(prov_s, sizeof prov_s, prov);
            sanitize_field(lab_s, sizeof lab_s, p->label);
            sanitize_field(pname_s, sizeof pname_s, p->pname);
            if (fprintf(of, "%s\t%s\t%s\t%s\t%s\t%u\t%u\t%zu\t%s\t%s\t%s\t%zu\t%d\t%d\t%zu\t%d\t%d\t%d\t%s\n",
                        lay_s, id, cat_s, grp_s, prov_s, w, h, raw_bytes, kLayoutNames[layout],
                        lab_s, pname_s, sn, erc, drc, dn, codec_rt_ok, raw_rt_ok, conv_ok, err) < 0) {
                fprintf(stderr, "output write failed\n"); return 2;
            }
            if (out && p->free_fn) p->free_fn(out);
            if (dec && p->free_fn) p->free_fn(dec);
        }
        total_raw_bytes += (unsigned long long)raw_bytes;
        total_failures += (unsigned long long)item_failures;
        ++total_items;
        free(raw);
        if (layout == LAYOUT_NV12 || layout == LAYOUT_NV12A) { free(conv); free(back); }
        if (progress_every > 0 && (total_items % progress_every) == 0) {
            fprintf(stderr, "[%s] processed %llu items, failures=%llu, raw_bytes=%llu, elapsed=%lds\n",
                    kLayoutNames[layout], total_items, total_failures, total_raw_bytes,
                    (long)(time(NULL) - t_start));
        }
    }
    if (total_items == 0) {
        fprintf(stderr, "manifest has no rows: %s\n", manifest_path);
        return 2;
    }
    fclose(of);
    fclose(mf);
    free(line);
    for (pi = 0; pi < nplugins; ++pi) {
        fprintf(stderr, "SUMMARY layout=%s items=%llu raw_bytes=%llu label=%s stream_bytes=%llu\n",
                kLayoutNames[layout], total_items, total_raw_bytes, plugins[pi].label, stream_sums[pi]);
    }
    fprintf(stderr, "RESULT layout=%s items=%llu failures=%llu elapsed=%lds out=%s\n",
            kLayoutNames[layout], total_items, total_failures, (long)(time(NULL) - t_start), out_path);
    for (pi = 0; pi < nplugins; ++pi) {
        free(plugins[pi].path); free(plugins[pi].label);
        if (plugins[pi].handle) dlclose(plugins[pi].handle);
    }
    free(plugins);
    free(stream_sums);
    return total_failures == 0 ? 0 : 1;
}
