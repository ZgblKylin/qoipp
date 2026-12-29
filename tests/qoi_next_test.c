/* Independent sample addressing and format enumeration, not the codec's views. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "qoi_next.h"

#ifdef QOI_NEXT_TEST_SIMD
size_t vector_encode_into(void *, size_t, const void *, size_t, const qoi_next_desc *);
int vector_decode_into(void *, size_t, const void *, size_t, qoi_next_desc *, int);
#endif

#define CHECK(x) do { if (!(x)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); \
} } while (0)

typedef unsigned char byte;
static uint32_t seed = 1234567;
static unsigned random32(void) {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return seed;
}

static byte *buffer(size_t n) {
    byte *p = (byte *)malloc(n);
    CHECK(p);
    memset(p, 0xdb, n);
    return p;
}

static const char *const rgb_order[] = {
    "", "BGR", "BGRA", "RGB", "RGBA", "ARGB", "ABGR", "RBG", "GRB", "GBR", "BRG",
    "ARBG", "AGRB", "AGBR", "ABRG", "RAGB", "RABG", "GARB", "GABR", "BARG", "BAGR",
    "RGAB", "RBAG", "GRAB", "GBAR", "BRAG", "BGAR", "RBGA", "GRBA", "GBRA", "BRGA"
};

static int canonical(unsigned f, unsigned w, unsigned h) {
    if ((f >= 1 && f <= 30) || (f >= 65 && f <= 94))
        return (int)strlen(rgb_order[f%64]);
    if ((f >= 0xa0 && f <= 0xb5) || (f >= 0xc0 && f <= 0xd5))
        return f % 4 < 2 ? (int)((f & 28) + 192) : 0;
    if (f == 128 || f == 129) return 192;
    if (f == 132 || f == 133) return 196;
    if (f >= 136 && f <= 139 && w%2 == 0) return 200;
    if ((f == 144 || f == 145) && (w|h)%2 == 0) return 208;
    return 0;
}

static unsigned sample_count(unsigned m, unsigned w, unsigned h) {
    if (m < 128) return w*h*m;
    unsigned cw = m >= 200 ? (w+1)/2 : w;
    unsigned ch = m >= 208 ? (h+1)/2 : h;
    return w*h*(m & 4 ? 2 : 1) + 2*cw*ch;
}

/* Reformat canonical packed RGB or consecutive Y/U/V[/A] planes. */
static void convert(byte *out, const byte *src, unsigned w, unsigned h, unsigned f) {
    unsigned m = canonical(f, w, h), n = w*h;
    if (m < 128) {
        const char *names = "RGBA", *perm = rgb_order[f%64];
        for (unsigned i = 0; i < n; i++)
            for (unsigned c = 0; c < m; c++)
                out[f > 64 ? c*n+i : m*i+c] = src[m*i + (strchr(names, perm[c])-names)];
        return;
    }
    unsigned cw = m >= 200 ? (w+1)/2 : w, ch = m >= 208 ? (h+1)/2 : h;
    unsigned nc = cw*ch;
    const byte *u = src+n, *v = u+nc, *a = v+nc;
    if (f >= 160) {
        memcpy(out, src, n);
        for (unsigned i = 0; i < nc; i++) {
            out[n + (f < 192 ? 2*i : i)] = (f&1 ? v : u)[i];
            out[n + (f < 192 ? 2*i+1 : nc+i)] = (f&1 ? u : v)[i];
        }
        if (m & 4) memcpy(out+n+2*nc, a, n);
    } else if (f < 136) {
        for (unsigned i = 0; i < n; i++) {
            if (m & 4) *out++ = a[i];
            *out++ = src[i];
            *out++ = (f&1 ? v : u)[i];
            *out++ = (f&1 ? u : v)[i];
        }
    } else if (f < 144) {
        const char *patterns[] = {"YUYV", "UYVY", "YVYU", "VYUY"};
        for (unsigned i = 0, j = 0; i < nc; i++)
            for (unsigned k = 0; k < 4; k++) {
                char c = patterns[f-136][k];
                *out++ = c == 'Y' ? src[j++] : c == 'U' ? u[i] : v[i];
            }
    } else {
        for (unsigned y = 0, i = 0; y < h; y += 2) {
            for (unsigned x = 0; x < w; x += 2, i++) {
                memcpy(out, src+y*w+x, 2);
                memcpy(out+2, src+(y+1)*w+x, 2);
                out[4] = (f&1 ? v : u)[i];
                out[5] = (f&1 ? u : v)[i];
                out += 6;
            }
        }
    }
}

static void fill(byte *src, size_t size, unsigned pattern) {
    for (size_t i = 0; i < size; i++) {
        switch (pattern) {
        case 0: src[i] = 0; break;
        case 1: src[i] = 255; break;
        case 2: src[i] = (byte)random32(); break;
        case 3: src[i] = (byte)((i/111) * 5 + (random32() & 3)); break;
        case 4: src[i] = i%19 == 1 ? (byte)random32() : 37; break;
        default: src[i] = (byte)(i%31 ? i%11 : 255); break;
        }
    }
}

static void layouts(unsigned w, unsigned h, unsigned pattern) {
    static const byte models[] = {3,4,192,196,200,204,208,212};
    unsigned count = 0;
    for (unsigned f = 0; f < 256; f++) {
        qoi_next_desc d = {w,h,(byte)f,0};
        int m = canonical(f, w, h);
        CHECK(qoi_next_size(&d) == (m ? sample_count(m, w, h) : 0));
        CHECK((qoi_next_bound(&d) != 0) == (m != 0));
        count += !!m;
    }
    CHECK(count == 88u + 4*(w%2 == 0) + 2*((w|h)%2 == 0));
    for (unsigned mi = 0; mi < sizeof models; mi++) {
        byte m = models[mi];
        qoi_next_desc d = {w,h,m,(byte)(pattern%2)}, result;
        size_t size = sample_count(m, w, h), cap = qoi_next_bound(&d), len = 0;
        byte *src = buffer(size), *alt = buffer(size), *decoded = buffer(size+2);
        fill(src, size, pattern);
        byte *encoded = (byte *)qoi_next_encode(src, &d, &len);
        CHECK(encoded && len <= cap && qoi_next_info(encoded, len, &result));
        CHECK(result.width == w && result.height == h && result.format == m);
        CHECK(result.colorspace == d.colorspace);
        byte *wire = buffer(len+2);
        for (unsigned f = 0; f < 256; f++) {
            if (canonical(f, w, h) != m) {
                if (f) CHECK(!qoi_next_decode_into(alt, size, encoded, len, &result, (int)f));
                continue;
            }
            d.format = (byte)f;
            convert(alt, src, w, h, f);
            CHECK(qoi_next_bound(&d) == cap);
            CHECK(qoi_next_encode_into(wire+1, len, alt, size, &d) == len);
            CHECK(!memcmp(wire+1, encoded, len));
#ifdef QOI_NEXT_TEST_SIMD
            CHECK(vector_decode_into(decoded+1, size, wire+1, len, &result, (int)f));
            CHECK(!memcmp(decoded+1, alt, size));
            CHECK(vector_encode_into(wire+1, len, alt, size, &d) == len);
            CHECK(!memcmp(wire+1, encoded, len));
#endif
            CHECK(wire[0] == 0xdb && wire[len+1] == 0xdb);
            CHECK(qoi_next_decode_into(decoded+1, size, wire+1, len, &result, (int)f));
            CHECK(result.format == f && result.width == w && result.height == h);
            CHECK(result.colorspace == d.colorspace && !memcmp(decoded+1, alt, size));
            CHECK(decoded[0] == 0xdb && decoded[size+1] == 0xdb);
        }
        byte *pixels = (byte *)qoi_next_decode(encoded, len, &result, 0);
        CHECK(pixels && result.format == m && !memcmp(src, pixels, size));
        free(pixels);
        free(wire);
        free(encoded);
        free(decoded);
        free(alt);
        free(src);
    }
}

static void failures(void) {
    qoi_next_desc d = {17, 3, 4, 1}, result = {1,2,3,0}, invalid = d;
    byte src[17*3*4], out[sizeof src];
    size_t len, cap = qoi_next_bound(&d);
    byte *stream = buffer(cap+1);
    fill(src, sizeof src, 2);
    CHECK(!qoi_next_size(NULL) && !qoi_next_bound(NULL));
    invalid.width = 0;
    CHECK(!qoi_next_size(&invalid));
    invalid.width = invalid.height = UINT32_MAX;
    CHECK(!qoi_next_bound(&invalid));
    invalid = d;
    invalid.colorspace = 2;
    CHECK(!qoi_next_size(&invalid));
    CHECK(!qoi_next_encode(NULL, &d, &len));
    CHECK(!qoi_next_encode(src, &d, NULL));
    CHECK(!qoi_next_encode(src, NULL, &len));
    CHECK(!qoi_next_encode_into(stream, cap, src, sizeof src-1, &d));
    CHECK(!qoi_next_encode_into(NULL, cap, src, sizeof src, &d));
    len = qoi_next_encode_into(stream, cap, src, sizeof src, &d);
    CHECK(len > 20 && len <= cap);
    CHECK(!qoi_next_decode_into(out, sizeof out-1, stream, len, &result, 0));
    CHECK(!qoi_next_decode_into(out, sizeof out, stream, len, &result, -1));
    CHECK(!qoi_next_decode_into(out, sizeof out, stream, len, &result, 260));
    CHECK(!qoi_next_decode_into(out, sizeof out, stream, len, &result, 3));
    CHECK(!qoi_next_decode_into(NULL, sizeof out, stream, len, &result, 0));
    CHECK(!qoi_next_decode(stream, len, NULL, 0));
    CHECK(!qoi_next_decode(NULL, len, &result, 0));
    CHECK(!qoi_next_info(stream, len, NULL));
    CHECK(!qoi_next_decode_into(out, sizeof out, stream, len+1, &result, 0));
    for (unsigned i = 0; i < 21; i++) {
        byte saved = stream[i];
        stream[i] = 255;
        CHECK(!qoi_next_decode_into(out, sizeof out, stream, len, &result, 0));
        stream[i] = saved;
    }
    stream[20] = 4;
    CHECK(!qoi_next_decode_into(out, sizeof out, stream, len, &result, 0));
    CHECK(result.width == 1 && result.height == 2 && result.format == 3);
    free(stream);
}

static void mutations(void) {
    for (unsigned i = 0; i < 2500; i++) {
        unsigned w = 1+random32()%530, h = 1+random32()%(i%13 == 0 ? 139 : 9);
        static const byte fmt[] = {3,4,192,196,200,204,208,212,176,180,65,67};
        qoi_next_desc d = {w,h,fmt[random32()%sizeof fmt],(byte)(i%2)}, r;
        size_t cap = qoi_next_bound(&d), n = qoi_next_size(&d);
        byte *wire = buffer(cap), *src = buffer(n), *out = buffer(n);
        fill(src, n, i%6);
        size_t len = qoi_next_encode_into(wire, cap, src, n, &d);
        CHECK(len && len <= cap);
        byte *trim = buffer(len);
        memcpy(trim, wire, len);
        CHECK(qoi_next_decode_into(out, n, trim, len, &r, d.format));
        CHECK(!memcmp(src, out, n));
#ifdef QOI_NEXT_TEST_SIMD
        CHECK(vector_encode_into(wire, cap, src, n, &d) == len);
        CHECK(!memcmp(trim, wire, len));
        CHECK(vector_decode_into(out, n, trim, len, &r, d.format));
        CHECK(!memcmp(src, out, n));
#endif
        size_t step = i < 20 ? 1 : len;
        for (size_t j = len; j > 0; j -= step) {
            byte *shortbuf = buffer(j);
            memcpy(shortbuf, wire, j-1);
            CHECK(!qoi_next_decode_into(out, n, shortbuf, j-1, &r, d.format));
            CHECK(!qoi_next_encode_into(shortbuf, j-1, src, n, &d));
            CHECK(shortbuf[j-1] == 0xdb);
            free(shortbuf);
        }
        for (unsigned j = 0; j < 16; j++) {
            size_t p = random32()%len;
            byte save = trim[p];
            trim[p] ^= (byte)(1u << (random32()%8));
            int valid = qoi_next_decode_into(out, n, trim, len, &r, d.format);
#ifdef QOI_NEXT_TEST_SIMD
            CHECK(valid == vector_decode_into(out, n, trim, len, &r, d.format));
#else
            (void)valid;
#endif
            trim[p] = save;
        }
        free(trim);
        free(src);
        free(wire);
        free(out);
    }
}

static void unequal_octet(void) {
    /* Zigzag deltas 4,6,8,10,12,14,2,4 agree only at the ends. */
    const byte gray[] = {2,5,9,14,20,27,28,30};
    qoi_next_desc d = {8,1,QOI_NEXT_RGB,0}, result;
    byte rgb[8*3], decoded[sizeof rgb], wire[20+6+2];
    for (unsigned i = 0; i < 8; i++) memset(rgb+3*i, gray[i], 3);
    CHECK(qoi_next_encode_into(wire, sizeof wire, rgb, sizeof rgb, &d) == sizeof wire);
    CHECK(wire[21] == 4);
    CHECK(qoi_next_decode_into(decoded, sizeof decoded, wire, sizeof wire, &result, 0));
    CHECK(!memcmp(decoded, rgb, sizeof rgb));
}

static void initial_run(void) {
    /* Each plane can copy its virtual zero row for the full tile height. */
    qoi_next_desc d = {16,64,QOI_NEXT_I444,0}, result;
    byte planes[16*64*3] = {0}, decoded[sizeof planes], wire[16+3*4+3];
    CHECK(qoi_next_encode_into(wire, sizeof wire, planes, sizeof planes, &d) == sizeof wire);
    CHECK(wire[28] == 64 && wire[29] == 64 && wire[30] == 64);
    memset(decoded, 0xdb, sizeof decoded);
    CHECK(qoi_next_decode_into(decoded, sizeof decoded, wire, sizeof wire, &result, 0));
    CHECK(!memcmp(decoded, planes, sizeof planes));
}

static void compact_tags(void) {
    /* The first and middle pairs need 8 bits. The other 14 all need 3.
     * Only the two exceptions should appear between the mask and payload. */
    qoi_next_desc d = {256,1,QOI_NEXT_RGB,0}, result;
    byte rgb[256*3], decoded[sizeof rgb], wire[20 + 5 + 2*16 + 14*6 + 2];
    const byte prefix[] = {128+71,1,1,0x88,0x88};
    for (unsigned i = 0; i < 256; i++) {
        byte v = (i & 1) ? 0 : (i%128 < 16 ? 100 : 3);
        memset(rgb+3*i, v, 3);
    }
    CHECK(qoi_next_encode_into(wire, sizeof wire, rgb, sizeof rgb, &d) == sizeof wire);
    CHECK(!memcmp(wire+20, prefix, sizeof prefix));
    CHECK(qoi_next_decode_into(decoded, sizeof decoded, wire, sizeof wire, &result, 0));
    CHECK(!memcmp(decoded, rgb, sizeof rgb));
}

static void gradient_vector(void) {
    /* G starts at 253, then adds a ramp across two octet boundaries,
     * then subtracts one independently in every column. Ignore padding. */
    const byte frame[] = {
        'q','o','i','n',2,0,0,0, 17,0,0,0, 3,0,0,0, 40,0,0,0,
        66,253, 0,0,
        128+67,0x99,0x09,2,2,2, 0,0,
        67,0x99,0x09,1,1,1, 0,0
    };
    byte rgb[17*3*3];
    qoi_next_desc d;
    CHECK(qoi_next_decode_into(rgb, sizeof rgb, frame, sizeof frame, &d, 0));
    for (unsigned i = 0; i < 17*3; i++) {
        CHECK(rgb[i] == 253);
        CHECK(rgb[i+51] == (byte)(254+i/3));
        CHECK(rgb[i+102] == (byte)(253+i/3));
    }
}

static void gradient_limit(void) {
    /* A full row of -1 deltas over white reaches 256*255+255 in the
     * final 16-bit lane. The one-bit default supplies all 32 octets. */
    byte wire[61] = {
        'q','o','i','n',2,0,0,0, 0,1,0,0, 2,0,0,0, 61,0,0,0,
        66,255,0,0, 128+69,0,0
    };
    byte rgb[2*256*3];
    qoi_next_desc d;
    memset(wire+27, 255, 32);
    CHECK(qoi_next_decode_into(rgb, sizeof rgb, wire, sizeof wire, &d, 0));
    for (unsigned i = 0; i < 256*3; i++) {
        CHECK(rgb[i] == 255);
        CHECK(rgb[256*3+i] == (byte)(254-i/3));
    }
}

static void gradient_choice(void) {
    /* A constant vertical delta of 37 needs only one gradient residual.
     * The remaining octets of G and both colour differences are zero. */
    qoi_next_desc d = {256,2,QOI_NEXT_RGB,0}, result;
    byte rgb[256*2*3], decoded[sizeof rgb], wire[sizeof rgb+26];
    const byte second[] = {128+68,1,0,10,1,74,0,0};
    for (unsigned i = 0; i < 256; i++) {
        memset(rgb+3*i, i, 3);
        memset(rgb+3*(256+i), (byte)(i+37), 3);
    }
    size_t n = qoi_next_encode_into(wire, sizeof wire, rgb, sizeof rgb, &d);
    CHECK(n >= sizeof second && !memcmp(wire+n-sizeof second, second, sizeof second));
    CHECK(qoi_next_decode_into(decoded, sizeof decoded, wire, n, &result, 0));
    CHECK(!memcmp(decoded, rgb, sizeof rgb));
}

static void vectors(void) {
    /* Complete 2x1 RGB stream with one packed G row, constant R-G and zero B-G. */
    byte stream[] = {
        'q','o','i','n',2,0,0,0, 2,0,0,0, 1,0,0,0, 26,0,0,0,
        128+67,1,1, 66,1, 0
    };
    byte pixels[6];
    const byte expected[] = {0,255,255, 0,255,255};
    qoi_next_desc d;
    CHECK(qoi_next_decode_into(pixels, sizeof pixels, stream, sizeof stream, &d, 0));
    CHECK(!memcmp(pixels, expected, sizeof pixels));
    stream[4] = 1;
    CHECK(!qoi_next_info(stream, sizeof stream, &d));
    stream[4] = 2;
    /* Reserved row opcode, oversized run, missing payload, mask position
     * beyond the last pair and inconsistent sparse element count. */
    static const byte bad[][6] = {
        {255,0,0,0,0,0}, {2,0,0,0,0,0}, {67,8,0,0,0,0},
        {68,2,0,0,0,0}, {67,10,3,1,0,0}, {67,10,0,1,0,0},
        {128+65,0,0,0,0,0}, {128+66,1,0,0,0,0}, {128+77,0,0,0,0,0}
    };
    for (unsigned i = 0; i < sizeof bad/sizeof *bad; i++) {
        memcpy(stream+20, bad[i], 6);
        CHECK(!qoi_next_decode_into(pixels, sizeof pixels, stream, sizeof stream, &d, 0));
    }
}

#ifndef QOI_NEXT_NO_STDIO
static void file_io(const char *path) {
    byte src[27];
    qoi_next_desc d = {3,3,QOI_NEXT_RGB,0}, result;
    fill(src, sizeof src, 2);
    CHECK(!qoi_next_read(NULL, &result, 0));
    CHECK(!qoi_next_write(NULL, src, &d));
    CHECK(qoi_next_write(path, src, &d));
    byte *pixels = (byte *)qoi_next_read(path, &result, QOI_NEXT_RGB);
    CHECK(pixels && !memcmp(src, pixels, sizeof src));
    free(pixels);
    CHECK(remove(path) == 0);
}
#endif

int main(int argc, char **argv) {
    static const unsigned widths[] = {1,2,7,8,9,15,16,17,31,63,128,255,256,257,513,514};
    unequal_octet();
    for (unsigned i = 0; i < sizeof widths/sizeof *widths; i++)
        for (unsigned j = 0; j < 6; j++) layouts(widths[i], 1+(i+j)%6, j);
    for (unsigned j = 0; j < 6; j++) layouts(258, 62+j, j);
    failures();
    initial_run();
    compact_tags();
    gradient_vector();
    gradient_limit();
    gradient_choice();
    vectors();
    mutations();
#ifndef QOI_NEXT_NO_STDIO
    if (argc == 2) file_io(argv[1]);
#else
    (void)argc;
    (void)argv;
#endif
    puts("QOI Next: 256 format values, layout equivalence, bounds and mutations passed");
    return 0;
}
