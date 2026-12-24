/* AArch64 测试驱动共用的布局描述与逻辑样本生成辅助（独立于原型实现）。 */
#ifndef ARM64_LAYOUT_H
#define ARM64_LAYOUT_H

#include "qoi_next_proto.h"
#include <stddef.h>
#include <stdint.h>

typedef enum {
    LK_RGB_PACKED = 1,
    LK_RGB_PLANAR,
    LK_YUV_PLANAR,
    LK_YUV_SEMI,
    LK_YUV_PACKED444,
    LK_YUV_PACKED422,
    LK_YUV_PACKED420
} LayoutKind;

/* 仅由 format 字节推导出的语义（不含尺寸）。 */
typedef struct {
    uint32_t fmt;
    LayoutKind kind;
    int model;          /* 0=RGB, 1=YUV */
    int sampling;       /* 0=444, 1=422, 2=420 */
    int alpha;
    int order;          /* 低两位；RGB 时是 1..30 的排列编号 */
    char perm[5];       /* RGB 通道顺序，如 "RGBA" */
    int comps;          /* RGB 分量数 3 或 4 */
    int requires_even_w;
    int requires_even_h;
} LayoutSpec;

/* 由 format 与宽高共同推导出的内存平面行字节数。 */
typedef struct {
    LayoutSpec spec;
    int nplanes;
    struct {
        uint32_t width;
        uint32_t height;
        uint32_t row_bytes;
    } plane[5];
} Layout;

/* 逻辑图像：RGB 的 p[0..2]=R,G,B, p[3]=A；YUV 的 p[0]=Y, p[1]=U, p[2]=V, p[3]=A。 */
typedef struct {
    int model;
    int sampling;
    int alpha;
    uint32_t w, h, cw, ch;
    uint8_t *p[4];
} Canon;

/* 带填充 stride 的一组输出平面。 */
typedef struct {
    Layout layout;
    uint8_t *data[5];
    size_t stride[5];
    size_t cap[5];
} OwnedBuf;

enum {
    PAT_FLAT = 1,
    PAT_GRADIENT,
    PAT_DIFF4,
    PAT_NOISE,
    PAT_DICT,
    PAT_WRAP,
    PAT_MIXED
};

int arm64_format_spec(uint32_t fmt, LayoutSpec *spec);
int arm64_layout_for_dims(const LayoutSpec *spec, uint32_t w, uint32_t h, Layout *layout);
const char *arm64_layout_kind_name(LayoutKind kind);
int arm64_canon_make(Canon *c, int model, int sampling, int alpha, uint32_t w, uint32_t h, int pattern);
void arm64_canon_free(Canon *c);
int arm64_owned_alloc(OwnedBuf *o, const Layout *layout, size_t pad_bytes, uint8_t sentinel);
void arm64_owned_free(OwnedBuf *o);
void arm64_serialize(const Layout *layout, const Canon *c, uint8_t *const *data, const size_t *strides);
qn_desc arm64_make_encode_desc(const OwnedBuf *o, uint32_t fmt, uint32_t w, uint32_t h, const qn_options *opt);
qn_desc arm64_make_decode_desc(OwnedBuf *o, uint32_t fmt, uint32_t w, uint32_t h, int fill_dims, const qn_options *opt);
uint64_t arm64_fnv64(const uint8_t *data, size_t size);

#endif
