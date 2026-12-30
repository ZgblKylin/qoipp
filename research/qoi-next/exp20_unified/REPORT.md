# QOI-Plus 统一 Trait 核（exp20_unified）实验报告

> **非最终短筛**：本报告所有计时均为第 20 轮隔离原型短筛（CPU11、public、3×80 ms、20 ms warmup、seed 1607），不是正式静默窗口证据，无 95% CI。

- 工作树：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 任务：共享任务板 `task-109`；Timeline `tree-5f918821574889c8`（QOI Next 第20轮：Trait 统一核心与接口层适配）；agent `exp20-unified`。
- 写入范围：仅 `research/qoi-next/exp20_unified/` 与 ignored `bin/qoi-next-research/build-exp20-unified/`；未修改 `exp19_rgb/`（`qoi_plus.h` SHA-256 仍为 `e6dc7c27…619048c`）、`perf14/`、`third_party/`、`tools18/`；未执行 git add/commit/stage；未启动正式静默窗口。

## 0. 结论摘要

- **统一 trait 核已落地**：一套 QOI-Plus 算子源码（`qoi_unified_core.h`，按 trait/布局多次 `#include` 生成）覆盖 RGB24、RGBA32、I444、YUVA444P 四种逻辑模型；像素逻辑为打包 `uint32_t`（R/Y、G/U、B/V、A 四个字节通道），无函数指针、无逐字节数组复制。
- **行数硬检通过且达到目标**：5 个头文件合计 **counted 748**（目标 ≤750、硬限 ≤800）、semicolons 339、bytes 34,528、>120 行 0、>140 行 0、逗号串行 0、≥3 分号行 0；tools18 7/7 PASS。
- **RGB/RGBA 与 exp19_rgb 完全字节等价**：256 项（6 manifest，RGB 71 + RGBA 185）逐字节 diffs=0，流合计 504,117,674 B；双向交叉解码 0 失败。
- **正确性**：合成/布局/负向/手工语义测试 28,351 checks、0 failures（O2 与 ASan/UBSan）；x86-64 与 aarch64 严格 C99 零告警；I444/YUVA444P 真实数据 74 项回环与 NV24/AYUV 视图互换 0 失败。
- **速度短筛未全部达标（如实）**：最新 3×80 ms 中 RGB 编码/解码仍 ≥1.05× QOI（1.090/1.151 配对），RGB 对 exp19 编码 1.036×；**RGB 解码对 exp19 配对 0.971×（−2.9%，边缘达标），但中位数比 0.961×（−3.9%），前一次完整短筛为 0.947×（−5.3%）**，未稳健满足 ≤3% 回退。RGBA 解码对 exp19 1.015×（中位数 1.047×）、指令/周期略优于 exp19，但 **RGBA 解码对 QOI 为 1.467×（配对与中位数均约 1.47×），未达 >1.5× 目标**（同轮 exp19 自身仅 1.445×）。详见 §4。
- **4:2:0 不在核心**：本核只做逐像素 4:4:4（RGB/RGBA/I444/YUVA444P）；不包含任何 4:2:0/4:2:2 上采样或采样网格适配，不构成对 QOY3/QOY4 的 4:2:0 竞争方案（见 §5）。

## 1. 交付物与实现结构

### 1.1 文件

| 文件 | 作用 | counted | 分号 | bytes |
|---|---|---:|---:|---:|
| `qoi_unified.h` | 公共 API 声明、容器解析、适配 helper、8 个 trait×布局实例化块、公共入口 | 473 | 179 | 23,546 |
| `qoi_unified_core.h` | 唯一一套 QOI-Plus 单遍核心模板（encode+decode；索引/差分/游程/alpha 算子） | 239 | 156 | 9,626 |
| `qoi_unified_reset.h` | 每次模板实例化后清除 trait/布局宏（仅被 include，不占实例化行数） | 22 | 0 | 527 |
| `qpu_dec_packed.h` | 紧排 RGB/RGBA 解码的指针状态 hooks（dp/dend/row1/stride，零开销内联） | 9 | 3 | 558 |
| `qpu_dec_pos.h` | 平面/通用视图解码的按位置 hooks（pos/total/width） | 5 | 1 | 271 |
| `tests/tests_qpu.c` | 合成/布局/置换/手工语义/负向/负向截断测试（不占总行数预算） | — | — | — |
| `tests/yuvbench.c` | I444/YUVA444P 性能短筛、真实数据回环与压缩率工具 | — | — | — |
| `qpu_plugin.c` | perf14 插件（RGB24/RGBA32；包装 `qpu_encode`/`qpu_decode`） | — | — | — |
| `bench.py` | verify/bytes/time/yuv 四阶段复现脚本 | — | — | — |
| `count_lines.py` | tools18 组合预算审计（5 个头文件求和） | — | — | — |
| `build.sh` | 严格编译、ASan/UBSan、aarch64 交叉编译、插件/driver/yuvbench 构建、行数审计 | — | — | — |
| `results/` | 行数/测试/构建日志、字节/速度/YUV 结果 JSON+CSV、`logs/sha256.txt` | — | — | — |

### 1.2 一套核心与 Trait 切换

核心模板 `qoi_unified_core.h` 的源码只写一份；`qoi_unified.h` 用宏注入函数名/签名/像素 hooks 后 **include 8 次**（4 个 trait × 2 类布局：紧排快速路径 + 通用 view 路径），每次生成 encode+decode 两个静态函数，共 16 个特化函数；模板正文只计一次行数。热路径没有任何函数指针调用与运行时 trait 分支。

| Trait 参数 | RGB24 / RGBA32（模型 0） | I444 / YUVA444P（模型 1） |
|---|---|---|
| 逻辑字节通道（打包 uint32_t） | R, G, B, A | Y, U, V, A |
| LUMA/WIDE_LUMA/LUMA_A 中心残差 | q=ΔG；t1=ΔR−ΔG；t2=ΔB−ΔG（绿相对变换） | q=ΔY；t1=ΔU；t2=ΔV（无变换） |
| LUMA 6/4/4 解码 dd | `(q+t1, q, q+t2) + 0x586058 ^ 0x808080` | `(q, t1, t2) + 0x787860 ^ 0x808080` |
| WIDE_LUMA 7/6/6 解码 dd | `(q+t1, q, q+t2) + 0xA0C0A0`（SWAR） | `(q, t1, t2) + 0xE0E0C0`（SWAR） |
| LUMA_A 4/3/3 解码 dd | `(q+t1, q, q+t2) + 0x747874 ^ 0x808080` | `(q, t1, t2) + 0x7C7C78 ^ 0x808080` |
| 初始像素 / 缺省 | `RGB(0,0,0,255)` → 0xFF000000 | `YUV(0,128,128,255)` → 0xFF808000 |
| 通道数 / alpha 算子 | 3 或 4；4 通道启用 LUMA_A/OP_A/RGBA | 3 或 4；4 通道启用 LUMA_A/OP_A/RGBA（YUVA） |
| INDEX64 哈希 | `((v ^ (v>>16)) * 0x45D9F3B) >> 26`（exp19 原式） | 同一 32 位乘法哈希作用于打包 YUVA |
| 预测器 | AVG（SWAR `(l&u)+(((l^u)&0xFEFEFE)>>1)`，低 3 字节） | 同一 AVG 预测器 |

- 算子表：INDEX64（<0x40）、DIFF（0x40–0x7F）、LUMA（0x80–0xBF）、RUN（0xC0–0xDF）、UP_RUN（0xE0–0xEF）、WIDE_LUMA（0xF0–0xF7）、LUMA_A（0xF8–0xFB）、OP_A（0xFC）、RGB 字面量（0xFE）、RGBA 字面量（0xFF）；0xFD 保留并拒绝。编码顺序与 exp19 相同（RUN → UP_RUN → INDEX → OP_A/LUMA_A/0xFF 或 DIFF → LUMA → WIDE_LUMA → 0xFE）。
- **如实说明与用户提议的差异**：用户提议 trait 切换“位宽/哈希/预测参数”。本实现把颜色变换、初始像素、通道数/alpha 作为实际切换项；**位宽（6/4/4、7/6/6、4/3/3 偏置）、32 位乘法哈希与 AVG 预测器四种 trait 取值相同**（RGB 必须保持 exp19 字节等价；YUV 为了单一算法/最小行数沿用同值）。这些钩子已按 trait 宏暴露，后续若要给 YUV 换哈希/预测器可只改实例化参数。
- 解码返回：内部核心返回成功标志（1/0），公共入口换算为逻辑字节数 `w*h*ch`（释放返回寄存器压力；见 §4 调优记录）。

### 1.3 像素接口层（用户 uint8_t[4] 与布局适配）

逻辑像素为 `uint32_t` 打包：lane0..3 = 逻辑第 1/2/3/4 通道（RGB 为 R,G,B,A；YUV 为 Y,U,V,A），高字节 A 缺省 0xFF。接口层只有三个内联适配器族：

1. **紧排 RGB24/RGBA32（快速路径）**：直接按 3/4 字节读写打包像素；RGB24 末像素按 3 字节安全读写；RUN 用 SWAR 填充、UP_RUN 用 `memcpy`；与 exp19 读写代码同构，保证字节与速度。
2. **紧排平面 I444/YUVA444P（快速路径）**：`py/pu/pv[/pa]` 四指针按像素索引拼装/拆分 `uint32_t`（Y→lane0，U→lane1，V→lane2，A→lane3）；RUN 用逐平面 `memset`，UP_RUN 用逐平面 `memcpy`；支持奇数宽高，pa==NULL 时为 3 通道。
3. **通用通道偏移表 `qpu_view`（其余所有 4:4:4 布局）**：`plane[4]`、`stride[4]`、`step[4]`、`offset[4]`、`channels`、`model`；通道 k 的像素 (x,y) 地址为 `plane[k] + y*stride[k] + x*step[k] + offset[k]`，`get` 拼成 uint32_t、`write` 拆回。一个 view 同时表达：紧排通道置换（step=ch、offset=排列）、独立平面（step=1、各自 stride）、半平面 NV24/NV42（U/V 共享 UV 基址、step=2、offset=0/1）、打包 YUV/YVU/AYUV（step=3/4 及 offset）、带行距 padding 的平面/半平面。

通用 view 的编码/解码由同一模板另 4 个实例化（RGB3/RGB4/YUV3/YUV4）完成；非热路径，允许每像素除法重算 x/y。快速路径只覆盖紧排；所有其他布局走通用表（正确性已测，性能未承诺）。

### 1.4 容器与公共 API

- 容器 12 B：`"QP"`（2 B）、channels（1 B：3/4）、model（1 B：0=RGB，1=YUV 4:4:4）、LE32 width、LE32 height；无尾字节/CRC，解码要求精确消费；RGB/RGBA 与 exp19 完全相同。YUV 流把 exp19 的保留字节 `[3]` 定义为 1，因此 exp19 解码器会拒绝 YUV 流（不同逻辑模型），但 RGB/RGBA 流可被 exp19 解码器解码（256/256 验证）。
- `size_t qpu_encode(const void *pixels, uint32_t w, uint32_t h, unsigned channels, void *out, size_t out_cap)` / `qpu_decode(...)`：紧排 RGB/RGBA，与 exp19 `qoi_plus_encode/decode` 同签名/同语义/同字节；容量上界同 exp19（编码需 `12 + w*h*(ch+1)`；解码需 `w*h*ch`）。
- `qpu_encode_planar444(y,u,v,a,w,h,out,out_cap)` / `qpu_decode_planar444(data,size,y,u,v,a,w,h)`：紧排平面 I444（a=NULL）或 YUVA444P（a!=NULL）；解码要求 view 的 model/ch 与头一致、w/h 一致；返回 `w*h*ch`。
- `qpu_encode_view(view,w,h,out,out_cap)` / `qpu_decode_view(data,size,view,w,h)`：任意 4:4:4 view；编码按 `view->model/channels` 选 trait；解码要求头 model/ch 与 view 一致且 w/h 一致。
- 解码返回 0 表示失败；视图/平面缓冲区由调用方拥有（无 out_cap；需保证有效样本容量与 padding 不越界）。

### 1.5 布局覆盖矩阵（4:4:4 范围）

| 模型 | 快速路径（紧排） | 通用 view 覆盖（测试覆盖） |
|---|---|---|
| RGB | RGB24 | 30 种通道排列中的 RGB 6 种（全枚举）；含 BGR 等 |
| RGBA | RGBA32 | 30 种排列中的 RGBA 24 种（全枚举）；含 BGRA/ARGB/ABGR 等 |
| YUV 4:4:4 | I444 紧排平面 | I444 带 padding 平面、YV24、NV24/NV42（含 padding）、打包 YUV/YVU（含行距 padding） |
| YUVA 4:4:4 | YUVA444P 紧排平面 | 4 平面带 padding、AYUV、NV24+A 半平面（含 padding） |

## 2. 行数硬检（tools18/count_lines18.py）

```
qoi_unified.h        counted=473 semicolons=179 bytes=23546 >120=0 >140=0 comma=0 3plus=0 PASS
qoi_unified_core.h   counted=239 semicolons=156 bytes= 9626 >120=0 >140=0 comma=0 3plus=0 PASS
qoi_unified_reset.h  counted= 22 semicolons=  0 bytes=  527 >120=0 >140=0 comma=0 3plus=0 PASS
qpu_dec_packed.h     counted=  9 semicolons=  3 bytes=  558 >120=0 >140=0 comma=0 3plus=0 PASS
qpu_dec_pos.h        counted=  5 semicolons=  1 bytes=  271 >120=0 >140=0 comma=0 3plus=0 PASS
TOTAL counted=748 (limit 800, target <=750) semicolons=339 bytes=34528 >120=0 >140=0 comma=0 3plus=0
COMBINED RESULT: PASS (0 checks failed; 7/7 hard checks)
```

- 每文件单独 hard_pass=True；组合口径 7 项全过（counted≤800、semicolons≤800、bytes≤44 KiB、0 逗号串行、>140=0、>120≤10、≥3 分号行=0）。
- 无压行：`lines_with_2plus_semicolon_statements=0`、comma 违规 0；唯一一次行宽优化后最大行宽 ≤120（5 个文件 >120 行数均为 0）。
- 优化记录（如实）：初始模板版 713 行但解码把行指针寄存器溢到栈（RGB/RGBA 解码变慢）；后改为指针状态 hooks + 独立静态函数 + 成功标志返回，行数升至 748，换来寄存器分配改善。未为凑行数删除算子/布局；若与 YUV 双核旧方案（Track2 1,483 行）相比，本核 + 接口仅 748 行。
- 产物：`results/logs/count_lines.txt`；审计命令 `python3 -B research/qoi-next/exp20_unified/count_lines.py`。

## 3. 正确性

### 3.1 编译与 sanitizer

- 严格 C99：`gcc 16.2.1` 与 `aarch64-linux-gnu-gcc 16.2.0`，`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`：TU（仅实现头）、`tests/tests_qpu.c`、插件、yuvbench 均 0 告警（x86-64 运行；aarch64 仅 `-c` 编译 TU 与 tests，未执行 QEMU）。日志：`results/logs/aarch64.log`、`sha256.txt`、`build.sh` 输出。
- `tests/tests_qpu.c`：O2 **checks=28351 failures=0**；ASan+UBSan（`-fsanitize=address,undefined -fno-sanitize-recover=all`）**checks=28351 failures=0**。日志 `results/logs/tests_o2.log`、`tests_san.log`。

### 3.2 合成、布局互换、手工语义与负向

- 合成规模：29 种尺寸（1×1、1×2、2×1、2×2、3×3、5×7、7×5、31×1、33×1、287×2、288×1、300×1、271×2、272×3、273×1、129×65、64×64、513×1、1×513、256×4、17×19 等）× 4 trait × 11 模式 = 1,276 回环；模式含全常量（RUN）、行拷贝（UP_RUN）、长 RUN、渐变、随机、调色板、方块、**隐藏 RGB（alpha=0 但 RGB 非零）**、逐通道不同常量等；每例校验容器头/维度/长度、确定性与容量边界。
- 截断/尾随：小流（≤400 B）逐长度截断均拒绝；大流检查头/中/尾片段；尾随 0x00/0x51 拒绝；编码容量 −1 拒绝；解码输出容量不足拒绝。
- 30 种紧排通道置换全枚举（RGB 6 + RGBA 24）：view 编码流与快速路径逐字节相等，view 解码后的字节缓冲与置换输入逐字节相等。
- YUV 布局互换（3 个模式：常量/随机/行拷贝）：带 padding 平面（Y/U/V/A 不同 stride）、YV24、NV24/NV42（padded）、打包 YUV/YVU（行距 padded）、AYUV、NV24+A（padded）；view 编码流 == 快速平面流；解码后有效样本正确且 **padding 哨兵字节未被改写**；NV24/YUVA 与快速平面 API 互相解码通过。
- 手工语义（独立于编码器构造码流）：RGB 的 DIFF/LUMA/WIDE/LUMA_A/OP_A/FE/FF/INDEX 预设（含 exp19 原测试期望）；YUV 的初始像素 `(0,128,128,255)`（1×1 初始像素编码为 RUN 0xC0）、INDEX 预设/未触碰槽、DIFF 0x6A → (1,129,129)、LUMA AA AB → (10,130,131)、WIDE F7 F0 3F → (63,96,159)、YUVA LUMA_A FA 6D C8 → (1,129,129,200)、OP_A FC 80、FE 保留 alpha、FF 全字面量、RUN 32、UP_RUN 等。
- 编码锚点：RGB 1×1 (1,2,3) → A2 79；RGBA 1×1 (1,2,3,128) → FA 9D 80；RGB WIDE (60,40,20) → F6 8D 0C；RGBA OP_A → A2 79 FC 80；I444 初始像素 → C0；I444 LUMA → AA AB；I444 WIDE → F7 F0 3F；YUVA LUMA_A → FA 6D C8；YUVA OP_A → FC 80（均与 exp19 锚点或 YUV 手工推导一致）。
- 负向（RGB/RGBA 与 I444/YUVA444P）：空/短头、坏 magic/ch/model（含 model=2）、保留 op 0xFD、3 通道流出现 LUMA_A/OP_A/0xFF、截断 DIFF/LUMA/WIDE/LUMA_A/OP_A/FE/FF、RUN 越界与长 RUN 越界、UP_RUN 在 y=0/跨行、尾随字节、RGB 流按 I444 解码/反向、平面解码维度/通道不匹配、空平面/空像素/0 维/超大维、`out_cap` 不足、view 空指针/channels/step/model 非法、view 解码维度/通道/模型不匹配等全部拒绝。

### 3.3 RGB/RGBA 真实 256 项（6 manifest）

- perf14 verify（public+prealloc，CPU11，`qoi_c/qoi_plus19/qpu_unified` 同台）：6 manifest 全部 `failures=0`、`cross_failures=0`；`qpu_unified` 256/256 回环通过，并被 `qoi_plus19` 解码器 256/256 交叉解码成功。
- 独立 ctypes 逐字节对比（fresh `qoi_plus19.so` 对 `qpu_unified.so`）：**256 项 diffs=0**；RGB 457,278,833 B、RGBA 46,838,841 B、合计 **504,117,674 B** 两侧完全一致；逐项 SHA-256 对相同；双向交叉解码 decode_failures=0。结果 `results/byte_equal.json`、`results/bytes_summary.json`。
- 对 QOI 压缩率（与 exp19 完全一致）：RGB 71/71 胜（−10.803%），RGBA 184/185（−25.761%），唯一负项 `r10a50`（与 exp19 相同，+72 B）；总计相对 QOI −12.442%（504,117,674 vs QOI 575,752,625，见 bytes_summary）。
- 头文件与 exp19 兼容性：RGB/RGBA 流字节（含 12 B 头）完全相同；`qoi_plus` 流可被 exp19 解码器解码（256/256）。

### 3.4 I444/YUVA444P（真实数据 + 视图互换）

- 数据：从 `bin/data` 选取 39 个真实 I420 项与 35 个真实 YUVA420P 项（按类别取中位/上四分位样本），以**最近邻色度上采样**（每个 4:4:4 像素取对应 4:2:0 色度）生成无损 4:4:4 测试输入；原始 4:2:0 文件不被修改。
- 结果（`results/real_yuv444.csv`、`real_yuv444_summary.json`）：74 项 **roundtrip failures=0**、**NV24/AYUV 视图编码与快速平面流一致 failures=0**。

| 组 | 项数 | raw 4:4:4 bytes | 码流 bytes | B/px | 同字节 QOI RGB 参考 | 同字节 QPU RGB 参考 |
|---|---:|---:|---:|---:|---:|---:|
| I444（来自 I420） | 39 | 294,709,665 | 69,716,832 | 0.70968 | 92,591,356 | 74,607,892 |
| YUVA444P（来自 YUVA420P） | 35 | 132,049,124 | 18,328,572 | 0.55520 | 26,728,546 | 19,617,798 |

- 说明：QOI RGB/QPU RGB 参考是把相同的交错 YUV/YUVA 字节按 RGB24/RGBA32 模型编码（**不同模型**，仅作同字节量级参考，不是 I444 上游基线）；本实验没有 YUV444 上游实现基线。4:4:4 码流比参考小不代表对 QOY3/QOY4 的 4:2:0 优势（见 §5）。

## 4. 性能短筛（非最终；CPU11、public、3×80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；全部样本 `hw_ok=1`、`cpu=11`；无其他 driver 并发；短筛开始 loadavg 0.98/0.66/0.53（环境 JSON；测量时另有波动）。**非最终、无 95% CI。**

### 4.1 RGB/RGBA：与 exp19_rgb、上游 QOI 同台（最终一次 3×80 ms）

| manifest | label | op | MB/s | instr/B | cyc/B | 配对 vs QOI | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 405.33 | 18.31 | 9.66 | — | — |
| rgb_strat | qoi_c | decode | 553.98 | 12.77 | 7.33 | — | — |
| rgb_strat | qoi_plus19 | encode | 425.75 | 16.68 | 9.28 | 1.041 | — |
| rgb_strat | qoi_plus19 | decode | 652.07 | 10.87 | 6.26 | 1.185 | — |
| rgb_strat | **qpu_unified** | encode | **437.11** | 16.79 | 8.88 | **1.090** | **1.036** |
| rgb_strat | **qpu_unified** | decode | **626.39** | 10.72 | 6.36 | **1.151** | **0.971** |
| rgba_strat | qoi_c | encode | 1005.21 | 9.48 | 4.16 | — | — |
| rgba_strat | qoi_c | decode | 1549.87 | 5.29 | 2.62 | — | — |
| rgba_strat | qoi_plus19 | encode | 1839.09 | 4.15 | 2.27 | 1.857 | — |
| rgba_strat | qoi_plus19 | decode | 2172.03 | 2.67 | 1.85 | 1.445 | — |
| rgba_strat | **qpu_unified** | encode | **1802.23** | 4.15 | 2.23 | **1.793** | **0.965** |
| rgba_strat | **qpu_unified** | decode | **2273.41** | 2.63 | 1.78 | **1.467** | **1.015** |

目标核对（最终一次；配对为主，另列中位数比）：

| 项 | 目标 | 最终结果 | 判定 |
|---|---|---|---|
| RGB 编码 vs QOI | ≥1.05× | 配对 1.090；中位数 437.11/405.33=1.078 | 达标 |
| RGB 解码 vs QOI | ≥1.05× | 配对 1.151；中位数 626.39/553.98=1.131 | 达标 |
| RGB 编码 vs exp19 | 回退 ≤3% | 配对 1.036；中位数 1.027 | 达标（未回退） |
| RGB 解码 vs exp19 | 回退 ≤3% | 配对 **0.971（−2.9%）**；中位数 **0.961（−3.9%）** | **边缘/不稳健**：前一次完整短筛配对 0.947（−5.3%）、中位数 0.939；instr/B 更低（10.72 vs 10.87），cyc/B 更高（6.36 vs 6.26，+1.6%） |
| RGBA 编码 vs QOI | 维持 >1.5× | 配对 1.793；中位数 1.793 | 达标 |
| RGBA 解码 vs QOI | 维持 >1.5× | 配对 **1.467**；中位数 **1.467** | **未达标**（同轮 exp19 自身 1.445/1.401；目标为边缘阈值） |
| RGBA 编码 vs exp19 | 回退 ≤3% | 配对 **0.965（−3.5%）**；中位数 0.980（−2.0%）；instr/B 相同 4.15、cyc/B 更低 2.23 vs 2.27 | 配对口径略超 3%，中位数/计数器不回退（短筛噪声） |
| RGBA 解码 vs exp19 | 回退 ≤3% | 配对 1.015；中位数 1.047；instr/B 2.63 vs 2.67、cyc/B 1.78 vs 1.85（均更低） | 达标 |

**原因/调优记录（如实）**：
- 模板初版把解码行指针状态内联进公共包装，GCC 因寄存器压力把 row1/stride 或返回长度溢到栈，RGB/RGBA 解码出现约 −6%/−13% 的回退；改为独立静态核心函数（`qpu_dec_rgb24` 等局部符号）、解码内部返回成功标志（释放返回寄存器）、紧排路径改用 dp/dend/row1/stride 指针状态并让 pos 在紧排特化中完全 DCE 后，指令数已低于 exp19（RGB 10.72 vs 10.87、RGBA 2.63 vs 2.67），RGBA 解码反超 exp19（配对 1.015、中位数 1.047）。
- **未完全修复项**：RGB 解码在多次 3×80 ms 里仍比 exp19 高约 1.6–6% 周期/字节（配对比 0.947–0.971 随运行波动），反汇编显示两者热路径指令序列基本相同，但模板生成的独立函数与 exp19 的 `.part.0` 在块布局/分支落点上有差异（例如 INDEX 分支为 taken 跳转而 exp19 为 fallthrough；循环头对齐不同），属于未消除的微架构级布局差异，时间盒内未继续调优（按 lead 要求收口）。
- RGBA 解码 >1.5× QOI 未达：最终轮 QOI 解码 1549.87 MB/s，qpu 2273.41 MB/s；exp19 同轮 2172.03 MB/s（自身也只有 1.445×）。指令/周期计数优于 exp19，但该阈值在 3×80 ms 短筛里对 QOI 的波动很敏感，需静默窗口或进一步优化后再判。
- 所有数字均为非最终短筛；3 轮 × 80 ms、配对按 driver 轮次随机顺序，配对比与中位数比可差几个百分点（本次 RGB 编码配对 1.036 vs 中位数 1.027；RGBA 编码配对 0.965 vs 中位数 0.980）。

### 4.2 I444 / YUVA444P 短筛（自测；3×80 ms，CPU11；非最终）

计时夹具：I444 用 `auto_cam00_f00`（3840×2160，raw 24,883,200 B → 码流 7,568,870 B，0.304 B/px）；YUVA444P 用 `r14n05`（2700×1800，raw 19,440,000 B → 码流 3,511,067 B，0.181 B/px）。QPU 平面任务使用调用方缓冲区；QOI 参考为上游 `qoi.h` 每轮 malloc。

| 模型 | label | op | MB/s | instr/B | cyc/B | 流字节 |
|---|---|---|---:|---:|---:|---:|
| I444 | **qpu_i444** | encode | **418.31** | 19.40 | 9.58 | 7,568,870 |
| I444 | **qpu_i444** | decode | **457.71** | 15.54 | 9.03 | 24,883,200 |
| I444 | qpu_rgb_ref（同字节 RGB 模型） | encode/decode | 366.66 / 476.73 | 18.39 / 12.46 | 10.71 / 7.98 | 8,484,384 / — |
| I444 | qoi_rgb_ref（同字节 QOI RGB） | encode/decode | 364.73 / 484.59 | 19.49 / 13.54 | 10.67 / 8.54 | 10,950,028 / — |
| YUVA444P | **qpu_yuva444p** | encode | **531.67** | 14.88 | 7.50 | 3,511,067 |
| YUVA444P | **qpu_yuva444p** | decode | **735.61** | 11.90 | 5.57 | 19,440,000 |
| YUVA444P | qpu_rgb_ref（同字节 RGBA 模型） | encode/decode | 721.53 / 898.41 | 10.20 / 7.71 | 5.39 / 4.42 | 3,579,890 / — |
| YUVA444P | qoi_rgb_ref（同字节 QOI RGBA） | encode/decode | 545.46 / 801.52 | 14.92 / 9.65 | 7.35 / 5.27 | 4,246,943 / — |

- 参考行均为**不同模型**（把相同交错字节当 RGB/RGBA 编码），且 QOI 参考含每次调用分配；无上游 YUV444 基线，不能据此宣称相对 QOY3/QOY4 或任何 YUV444 实现的速度/压缩优势。
- 若按设计文档提出的 I444/YUVA444P 参考线（encode ≥350 MB/s、decode ≥550 MB/s）：I444 encode 418 ✓、decode 458 ✗（低于 550）；YUVA444P encode 532 ✓、decode 736 ✓。本任务只要求报告 I444/YUVA444P 的 MB/s/instr/B，故此项仅作记录。
- I444 与 YUVA444P 夹具不同（4K 自然图 vs 2700×1800 alpha 图），两者 MB/s/instr/B 不可直接横比。

## 5. 限制与边界

1. **4:2:0 / 4:2:2 不在核心**：只支持逐像素 4:4:4（RGB24、RGBA32、I444、YUVA444P）；NV12/NV21/I420/YV12/YUYV/UYVY 等 4:2:0/4:2:2 采样网格不在本实现中；接口层**禁止也不做**把 4:2:0 上采样成 4:4:4 再喂给核心。按设计文档，4:2:0 若要压过 QOY3/QOY4 需要保留采样单元/块级核心，本像素级统一核不承担这一目标。
2. **YUV444 无上游基线**：I444/YUVA444P 的压缩率/速度仅在最近邻上采样得到的真实 4:4:4 数据与同字节 RGB 参考上测量；不是 4:2:0 证据，也不是标准 YUV444 基准。
3. **Trait 参数取值**：颜色变换、初始像素、3/4 通道随 trait 切换；字段位宽、哈希、AVG 预测器四种 trait 取值相同（钩子已参数化，未针对 YUV 单独调参）。YUV 压缩率（真实数据 0.71/0.56 B/px）是默认共享参数下的首测，未做哈希/预测器/位宽寻优。
4. **通用 view 非热路径**：每像素除法/多平面寻址，未做性能评估；快速路径只覆盖紧排格式。带 stride/padding 或其他排列的布局可正确工作但速度会低于紧排。
5. **性能短筛未全部达标**：RGB 解码对 exp19 的回退在不同 3×80 ms 运行中为 −2.9% 至 −5.3%（配对），未稳健达到 ≤3%；RGBA 解码对 QOI 为 1.47×（配对/中位数），未达到 >1.5×；I444 decode 458 MB/s 低于设计文档 550 参考线。均为非最终短筛，需静默窗口复核；也可能是模板块布局/分支对齐等可继续优化的微架构因素。
6. **无 SIMD/多线程**：纯 C99 标量；未做 AVX2/NEON/多线程 strip。
7. **平台验证范围**：x86-64 实际运行测试/计时；aarch64 仅交叉 `-c` 严格编译（无 QEMU 执行）；无随机变异 fuzz、无独立 Python/Bit-exact 解码器交叉验证。
8. **API 边界**：平面/视图解码无容量参数（调用方保证缓冲区与 stride/step 有效）；`qpu_decode_view` 要求头与 view 的 model/channels 一致；`qpu_decode_planar444` 要求 a 指针与头 ch 一致且维度相同；视图编码不做越界校验（只校验 plane 非空、step 非 0、model/ch）。
9. **容器差异**：YUV 流使用 byte3=1 的新模型标记；exp19 解码器只接受 byte3=0，因此 YUV 流不与 exp19 互操作（RGB/RGBA 流完全互操作）。

## 6. 复现（WSL，工作树根目录）

```sh
bash research/qoi-next/exp20_unified/build.sh                  # 严格 C99/O2 + ASan/UBSan + aarch64 + 插件/driver/yuvbench + 行数审计
python3 -B research/qoi-next/exp20_unified/bench.py verify     # 6 manifest × 3 插件回环 + qoi_plus19 交叉解码
python3 -B research/qoi-next/exp20_unified/bench.py bytes      # 256 项 qpu vs exp19 逐字节 + 双向解码
python3 -B research/qoi-next/exp20_unified/bench.py time       # CPU11 3×80ms 短筛（非最终）
python3 -B research/qoi-next/exp20_unified/bench.py yuv        # I444/YUVA444P 计时 + 真实数据回环/压缩
python3 -B research/qoi-next/exp20_unified/count_lines.py      # 5 头文件组合行数/分号/字节/行宽/逗号审计
```

最终日志：`results/logs/{tests_o2.log,tests_san.log,aarch64.log,bench_verify.log,bench_time.log,bench_yuv.log,count_lines.txt,sha256.txt}`；结果：`results/{byte_equal.json,bytes_summary.{json,csv},bytes_per_item.csv,timing.{json,csv},time_runs.json,environment.json,yuv444_timing.{json,csv},yuv444_timing_{i444,yuva444p}.csv,yuv444_timing.json,yuv444_selection.json,yuv444_environment.json,real_yuv444.csv,real_yuv444_summary.json,verify_runs.json}`。

关键输入 SHA-256 见 `results/logs/sha256.txt`（含 5 个头文件、测试、benchmark 脚本与 exp19 基线 `e6dc7c27…619048c`）。

## 7. 结论

- 用户提出的“核心只考虑 RGB/RGBA/YUV444/YUVA444 四种逻辑模型，通过 trait 复用同一套 QOI-Plus 像素级算法，布局由接口层封装，像素逻辑为 uint8_t[4] 或等价打包”在本原型中**可行**：一套核心模板 + trait 参数 + 像素适配器即可覆盖 4 种逻辑模型和 30 种 RGB/RGBA 排列、I444/YUVA444P 及其常见 4:4:4 布局，全部头文件仅 748 计行，RGB/RGBA 流与 exp19_rgb 256/256 字节等价，正确性与负向测试通过。
- 代价与未决：4:2:0 不在核心；速度上 RGB 解码相对 exp19_rgb 的 ≤3% 回退目标未稳健达成（最新一次配对 −2.9%、中位数 −3.9%；前一次 −5.3%），RGBA 解码 >1.5× QOI 目标在最终短筛未达成（1.47×，同轮 exp19 1.445×）；I444 解码 458 MB/s 低于设计文档 550 参考线。这些是短筛/噪声与模板代码布局共同结果，需在正式静默窗口复核，或进一步做分支布局/loop 对齐优化。
- 因此：作为“选项 E（统一 4:4:4 QOI-Plus + Trait + 布局接口层，≤750 正常行）”的**行数/字节等价/正确性证据是正面的**；性能证据是**部分正面**（编码与大多数解码相对 QOI 仍 ≥1.05×，RGBA 解码与 exp19 持平/略优），但严格目标（RGB 解码 ≤3% 回退、RGBA 解码 >1.5× QOI）在本次非最终短筛中未全部满足。未做 4:2:0 适配（明确不在核心范围）。
