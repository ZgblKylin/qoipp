# QP v1 core（4:4:4 统一 Trait 核）

本目录为冻结产物的逐字节副本（来源与 SHA 见 `../RELEASE_INFO.json` 与 `../SHA256SUMS.txt`）：

| 文件 | 角色 |
|---|---|
| `qoi_unified.h` | 公共 API + Trait/布局层；503 counted 行 |
| `qoi_unified_core.h` | 单遍核心模板；247 counted 行 |
| `QP-spec.md` / `QP-spec.pdf` | QP v1 规范；PDF 为 2 页 A4 |
| `qp_decode.py` | 仅依据 `QP-spec.md` 独立编写的 Python 解码器 |

合计预算：**750 counted / 357 分号 / 32,552 B**（≤800 / ≤800 / 44 KiB 全部 PASS）。
`strip64` 未定义；`model` 只能为 0（RGB）或 1（YUV 4:4:4），`channels` 为 3 或 4。

## 最小 C99 用法

```c
/* 恰好一个编译单元定义实现宏 */
#define QOI_UNIFIED_IMPLEMENTATION
#include "qoi_unified.h"

unsigned char *out = malloc(12u + w * h * (ch + 1u)); /* 最坏上界 */
size_t n = qpu_encode(pixels, w, h, ch, out, cap);   /* ch = 3 或 4；0=失败 */
size_t raw = qpu_decode(out, n, dst, dst_cap);       /* 0=失败 */
```

平面/其他 4:4:4 布局：`qpu_encode_planar444` / `qpu_decode_planar444`，或
`qpu_encode_view` / `qpu_decode_view`（`qpu_view` 给出 plane/stride/step/offset）。
平面与视图解码无容量参数，调用方必须保证输出缓冲与布局地址有效。

独立解码器由规范编写而非移植 C 代码；交叉脚本保留在源目录
`research/qoi-next/qp-spec21/crosscheck_qp.py`（10,500 fuzz，`errors=[]`）。
完整边界见 `QP-spec.md` §1/§6；证据见 `research/qoi-next/qp-spec21/REPORT.md`。
