/*
 * QOI Next 纯 C99 研究原型：稳定的测试 API。
 *
 * 码流布局、选项语义与覆盖范围见同目录 README.md。本头文件中的符号与契约
 * 供 bench、arm64 与测试长期依赖；原型格式本身尚未定稿。
 */
#ifndef QOI_NEXT_PROTO_H
#define QOI_NEXT_PROTO_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define QN_PROTO_API_VERSION 1u
#define QN_HEADER_SIZE 32u
#define QN_BLOCK_SAMPLES 16u
#define QN_DICT_SLOTS 64u

typedef enum qn_errcode {
    QN_OK = 0,
    QN_ERR_ARGUMENT = 1,  /* 空指针或非法调用参数 */
    QN_ERR_FORMAT = 2,    /* 未定义的 format 值，或解码目标与码流模型不符 */
    QN_ERR_DIMENSION = 3, /* 尺寸为 0、超出上限或与打包布局约束冲突 */
    QN_ERR_STRIDE = 4,    /* stride 小于该平面一行的字节数 */
    QN_ERR_CAPACITY = 5,  /* 输出缓冲区或平面可访问字节数不足 */
    QN_ERR_TRUNCATED = 6, /* 码流在读完之前结束 */
    QN_ERR_MAGIC = 7,
    QN_ERR_VERSION = 8,
    QN_ERR_CORRUPT = 9,   /* 保留位、非法标签、非法头字段或多余尾字节 */
    QN_ERR_OPTION = 10,   /* 选项越界或组合不合法 */
    QN_ERR_OVERFLOW = 11, /* 尺寸运算溢出 */
    QN_ERR_INDEX = 12,    /* INDEX 引用了未初始化的字典槽 */
    QN_ERR_TRAILING = 13  /* 完整解码后仍有剩余字节 */
} qn_errcode;

typedef enum qn_model {
    QN_MODEL_RGB = 0,
    QN_MODEL_YUV = 1
} qn_model;

typedef enum qn_sampling {
    QN_SAMPLING_444 = 0,
    QN_SAMPLING_422 = 1,
    QN_SAMPLING_420 = 2
} qn_sampling;

typedef enum qn_dict_mode {
    QN_DICT_NONE = 0,
    QN_DICT_DIRECT = 1,
    QN_DICT_FIFO = 2
} qn_dict_mode;

typedef enum qn_pred420 {
    QN_PRED_LEFT = 0,
    QN_PRED_UP = 1,
    QN_PRED_UP_LEFT = 2,
    QN_PRED_GRADIENT = 3,
    QN_PRED_AVERAGE = 4,
    QN_PRED_PAETH = 5
} qn_pred420;

/*
 * 内存格式取自 docs/qoi-next-spec.md 的 8 位枚举。常用值在此列出，其余合法值
 * 可由位布局直接构造（planar 为 0x40 | order；YUV 的位布局见该文档）。
 */
#define QN_FMT_RGB24 0x03u
#define QN_FMT_RGB 0x03u
#define QN_FMT_RGBA32 0x04u
#define QN_FMT_RGBA 0x04u
#define QN_FMT_BGR24 0x01u
#define QN_FMT_BGRA32 0x02u
#define QN_FMT_ARGB32 0x05u
#define QN_FMT_ABGR32 0x06u
#define QN_FMT_I444 0xC0u
#define QN_FMT_I422 0xC8u
#define QN_FMT_I420 0xD0u
#define QN_FMT_YUVA420 0xD4u
#define QN_FMT_YV12 0xD1u
#define QN_FMT_NV12 0xB0u
#define QN_FMT_NV21 0xB1u
#define QN_FMT_NV16 0xA8u
#define QN_FMT_NV61 0xA9u
#define QN_FMT_YUYV 0x88u
#define QN_FMT_UYVY 0x89u
#define QN_FMT_YVYU 0x8Au
#define QN_FMT_VYUY 0x8Bu
#define QN_FMT_YUV444 0x80u
#define QN_FMT_YVU444 0x81u
#define QN_FMT_AYUV 0x84u
#define QN_FMT_AYVU 0x85u

/*
 * 编码与解码选项。编码器使用全部字段；解码器只从码流头读取语义选项，
 * 并只把 swar 当作解码路径提示。其余字段在 qn_decode 的输入 desc 中被忽略。
 * raw_skip 与 swar 不进入码流。结构体预留字段必须置 0。
 */
typedef struct qn_options {
    uint8_t dict;          /* qn_dict_mode：0 none、1 direct 64、2 FIFO 64 */
    uint8_t diff2;         /* 1 启用 DIFF2，0 仅使用 DIFF4 */
    uint8_t rgb_transform; /* 1：RGB 流按 G、R-G、B-G 处理，A 独立 */
    uint8_t pred420;       /* 4:2:0 下行 Y 的固定预测器，qn_pred420 */
    uint8_t raw_skip;      /* 仅编码器：连续 RAW 阈值，0 关闭；见 README */
    uint8_t long_match;    /* 1 启用组级长匹配（实验） */
    uint8_t tag_group;     /* 0 或 16 / 32：局部 Tag 分组（实验） */
    uint8_t swar;          /* 仅解码器：1 选择 SWAR 差分还原路径 */
    uint8_t slice_rows;    /* 0 表示单 Slice，否则每个 Slice 的亮度行数 */
    uint8_t reserved[7];   /* 必须为 0 */
} qn_options;

typedef struct qn_plane {
    uint8_t *data;    /* 第一个有效样本的地址 */
    size_t stride;    /* 相邻行（打包 4:2:0 为相邻组行）的字节距离 */
    size_t capacity;  /* data 起可访问字节数；0 表示跳过该检查 */
} qn_plane;

typedef struct qn_desc {
    uint32_t width;
    uint32_t height;
    uint32_t format;  /* 未定义的 format 值（含高位）必须被拒绝 */
    qn_options options;
    qn_plane planes[5];
} qn_desc;

typedef struct qn_info {
    uint32_t width;
    uint32_t height;
    uint8_t model;    /* qn_model */
    uint8_t sampling; /* qn_sampling */
    uint8_t alpha;    /* 0 或 1 */
    qn_options options; /* 码流语义选项；raw_skip 与 swar 为 0 */
} qn_info;

/* 把 opt 设为基线：dict=direct、diff2=1，其余为 0。 */
void qn_options_default(qn_options *opt);

/* 校验单独的 format 值；返回 QN_OK 或 QN_ERR_FORMAT。 */
int qn_format_check(uint32_t format);

/*
 * 编码上界（含 32 字节头、Slice 目录、所有标签与载荷），失败返回 0。
 * 编码成功后的字节数不超过该值。
 */
size_t qn_encode_bound(const qn_desc *src);

/*
 * 编码整幅图像到调用方缓冲区。成功时 *out_size 为字节数（out_size 可为 NULL）。
 * 返回错误时 dst 可能已被部分写入。slice_rows>0 时码流含原型内嵌的 Slice 索引。
 */
int qn_encode(const qn_desc *src, uint8_t *dst, size_t dst_cap, size_t *out_size);

/* 只解析并校验 32 字节头及由它决定的几何，不读取载荷。 */
int qn_decode_info(const uint8_t *src, size_t src_size, qn_info *info);

/*
 * 解码到 dst 指定的布局。dst->width/height 为 0 时按码流头回填，否则必须与头一致；
 * 成功时回填 dst->width/height。dst->format 的模型、采样和 alpha 必须与码流一致。
 * dst->planes 的布局由 dst->format 决定（见 README）。
 * 成功时要求恰好消耗 src_size 字节；成功后可写出 *consumed（consumed 可为 NULL）。
 */
int qn_decode(const uint8_t *src, size_t src_size, qn_desc *dst, size_t *consumed);

/*
 * 独立解码第 slice_index 个 Slice，使用与整图解码相同的 dst 契约并写入整幅坐标。
 * 用于 Slice 并行；调用方可让多个线程共享同一输出缓冲区的不同行区间。
 * 需要 src 为完整码流；有 Slice 目录时按目录定位该段。
 */
int qn_decode_slice(const uint8_t *src, size_t src_size, uint32_t slice_index, qn_desc *dst);

/* 错误码名称；未知错误码返回 "unknown"。 */
const char *qn_error_str(int err);

#ifdef __cplusplus
}
#endif

#endif /* QOI_NEXT_PROTO_H */
