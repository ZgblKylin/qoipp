# QNC4 v1 extension core（4:2:0 / 4:2:2 共享采样 Trait 块核）

可选独立扩展，不属于 800 行 QP 主标准。文件为冻结产物的逐字节副本
（来源与 SHA 见 `../RELEASE_INFO.json` 与 `../SHA256SUMS.txt`）：

| 文件 | 角色 |
|---|---|
| `qoi_yuv.h` | 单头编解码器 + QNC4 容器/API；1382 counted 行 |
| `QNC4-spec.md` / `QNC4-spec.pdf` | QNC4 v1 扩展规范；PDF 为 2 页 A4 |
| `qnc4_decode.py` | 仅依据 `QNC4-spec.md` 独立编写的 Python 解码器 |

预算：**1382 counted / 1425 物理行 / 916 分号 / 58,033 B**；按独立扩展预算
（目标 ≤1350、止损 ≤1400）执行，超 800 / 800 / 44 KiB 主标准门禁（3/7 FAIL）。
Profiles：I420 `0x01`、YUVA420P `0x15`、I422 `0x41`、YUVA422P `0x55`。
14 B 容器，魔数 `QNC4`；旧 `QNC3` 魔数报 `MAGIC` 错误。

## 最小 C99 用法

```c
/* 恰好一个编译单元定义实现宏 */
#define QOI_NEXT_IMPLEMENTATION
#include "qoi_yuv.h"

qoi_next_desc d = {w, h, QOI_NEXT_I420, 0, 0}; /* format enum 2..5 */
uint8_t *stream; size_t size;
int rc = qoi_next_encode(raw, &d, &stream, &size);   /* 0=OK；stream 由 malloc 分配 */
void *pix;
rc = qoi_next_decode(stream, size, &d, QOI_NEXT_KEEP, &pix); /* 输出 malloc 分配 */
```

`qy_yuv_encode` / `qy_yuv_decode` 为底层原始载荷入口；`QOI_NEXT_ROW_RUN` 仅对
YUVA 格式合法。`hflags` 当前必须为 0；`strip64` 未定义。

交叉脚本保留在源目录 `research/qoi-next/qnc4-spec22/crosscheck_qnc4.py`
（10,500 fuzz，`errors=[]`）；证据见 `research/qoi-next/qnc4-spec22/REPORT.md`。
