# QOI Next 第二十一轮验证：E+ 代码/规范冻结（4:4:4 统一主核 750 行、4:2:0/4:2:2 共用采样 Trait 扩展核、双 2 页规范与独立复核）

> **EXPERIMENTAL / RC（代码与规范冻结；正式封板未完成）**：T1 `c99ref21_core` 2 头 **750 counted / 357 分号 / 32,552 B**，`tools18` 7/7 PASS（目标 ≤750、硬限 ≤800）；T2 `c99ref21_yuv` 单头 **1,382 counted / 916 分号 / 58,033 B**（超 ≤1,350 目标 32 行、未触 ≤1,400 止损；按主标准 800/800/44 KiB 三项硬检如实 FAIL，定位为可选扩展核）；QP/QNC3 两份规范各严格 **2 页 A4**，独立 Python 解码器与 C 参考交叉通过（各 10,500 fuzz，`errors=[]`）。**4:2:0 与 4:2:2 共用同一 16 样本块核、仅切换采样 Trait 已被实测证明可行**。
> **状态**：用户已确认按 **方案 E+** 走（4:4:4 统一 Trait 单核为正式核心标准 + 4:2:0/4:2:2 采样 Trait 块核为可选独立扩展头）；T1/T2 达到**代码冻结送检静默 Gate** 标准。独立复核结论为**技术证据 PASS（有前提）、正式封板 gate FAIL/未完成**：所有计时均为非最终短筛、无 95% CI；`wide16` 1,006 项全量回环、正式独占静默 95% CI Gate、最终集成与封板文档仍缺；`strip64`/独立 `rowzero`/SIMT 未实现（规范已明确不定义）；QNC3 与旧 spec16 存在同名版本冲突。用户 7 条约束整体仍 **FAIL**。

本轮按用户第 20 轮后的确认（E+）与追问（“420 和 422 是否可以使用同一套算法，不同的采样 trait 来实现？”）开展：T1 将 exp20_unified 5 头收敛为 2 头并修复 RGB 解码回退与 I444 平面短游程；T2 把 exp19_yuv 4:2:0 块核去重、合入单头并加入 `sy∈{2,1}` 采样 Trait，同时从真实 RGB/RGBA 派生 4:2:2 素材验证；并行交付 QP/QNC3 两份 2 页规范与独立 Python 解码器 + 10,500 fuzz（`spec21`）；独立复核（`verify21`）；本轮前后各调用一次 `/agy-headless`（`gemini-4-neon-xhigh`）做设计评审与交叉验收。后验收判定 T1/T2 达到送检静默 Gate 标准、420/422 共享采样 Trait 命题已被实现证明，并建议**第 21 轮先提交 RC（Code+Spec Freeze），第 22 轮完成独占静默 95% CI Gate + wide16 全量 + 终版封板**。

子报告：[c99ref21_core](../research/qoi-next/c99ref21_core/REPORT.md) · [c99ref21_yuv](../research/qoi-next/c99ref21_yuv/REPORT.md) · [qp-spec21](../research/qoi-next/qp-spec21/REPORT.md) · [qnc3-spec21](../research/qoi-next/qnc3-spec21/REPORT.md) · [round21-verify](../research/qoi-next/round21-verify/REPORT.md) · 迭代前/后讨论 [pre](../research/qoi-next/round21/agy/pre_round21_response.md) / [post](../research/qoi-next/round21/agy/post_round21_response.md)

## 0. 结论摘要

- **E+ 代码与规范冻结（RC）**：主标准 `c99ref21_core` 由 exp20 的 5 头收敛为 **2 头**（`qoi_unified.h` + `qoi_unified_core.h`），合计 **750 counted / 357 分号 / 32,552 B**，`tools18` **7/7 PASS**（≤800 硬限、≤750 目标）；扩展核 `c99ref21_yuv` 为**单头**（原 `qoi_yuv_api.h` 合入），**1,382 counted / 916 分号 / 58,033 B**，0 压行、0 逗号串行、仅 1 行 121 字符，超 1,350 目标 32 行但 ≤1,400 止损，按主标准 800/800/44 KiB 三项硬检如实 FAIL。两份规范（QP/QNC3）各严格 **2 页 A4**，最小字号分别为 8.63pt / 8.05pt。
- **用户问题的答案：420/422 共用一套算法、不同采样 Trait——可行，已被 T2 实测证明**。4:2:0 与 4:2:2 共用同一 16 样本 SWAR 块核的全部编解码主干，宏组层仅 4 处编译期差异：行组几何 32×2 vs 32×1、普通组头 4 B vs 3 B、Alpha 子头 4 块四码 vs 2 块三码、容器 flags `0x01/0x15` vs `0x41/0x55`；4:4:4 不进块核，仍由 T1 像素 Trait 核覆盖。**必须同时说明 5 项边界**：422 数据系 RGB 确定性派生（449 项，非原生采集）；上游 QOY 无 4:2:2 模式，不设虚假的“胜 QOY422”对比；同源聚合单调成立但逐项非全单调；扩展核按主标准 800 行口径超限（仅 ≤1,400 止损保留）；YUVA420P 对 exp19 短筛 0.95–0.958 倍尚待静默复核。
- **T1 4:4:4 主核正确性/性能**：256 项（RGB 71 + RGBA 185）与 exp19_rgb 逐字节 **diffs=0**、流合计 **504,117,674 B**、双向交叉解码 0 失败；O2 / ASan+UBSan / aarch64 QEMU 各 **checks=28,351 failures=0**；严格 C99 x86-64/aarch64 零告警；30 种通道排列 + 全部 4:4:4 布局/视图互换 + 真实 I444/YUVA444P 74 项回环 0 失败。短筛（CPU11，3×80 ms，非最终）：RGB 编 **411.32 MB/s**、解 **628.81 MB/s**（vs QOI 1.122/1.238；vs exp19 配对 1.071/1.018、中位 1.047/1.025；解码 instr/B 10.87→10.33）；RGBA 编 **1,753.66**、解 **2,308.92**（vs QOI 1.987/1.585，中位 2.057/1.605；vs exp19 配对 0.984/1.101、中位 1.093/1.101）；I444 编/解 **387.88/511.05 MB/s**（instr 19.40/13.04，解码旧 15.54→13.04）；YUVA444P 编/解 **539.54/732.80 MB/s**（14.88/10.00）。`strip64` 未实现。
- **T2 420/422 扩展核**：4:2:0 **506 项（8 个 YUV manifest，即 14 个 perf14 manifests 中全部 YUV 项）与 exp19 逐字节 diffs=0**、流合计 **713,096,861 B**、排序流 SHA `dad23a7c…9255d` 相同、双向交叉解码 0 失败、I420 **350/350 胜 QOY3**。短筛（CPU9，非最终）：I420 编/解 445.24/759.91 MB/s，vs exp19 中位比 1.010/1.090（verify 指正：按轮配对 1.0015/1.1169）、vs QOY3 中位比 1.124/1.448；YUVA vs QOY4 中位比 1.164/1.992 达标，但 vs exp19 中位比 **0.950/0.958 <0.98**（按轮配对 0.9574/0.9581），待静默复核。4:2:2 由 `bin/data` 292 rgb24 + 157 rgba32 = **449 项**按冻结 BT.601 整数公式 + 纯水平 2×1 盒平均确定性派生（4 布局 raw 合计 **11,043,738,294 B**、1,796 行 SHA，写 ignored、非原生），**898 项回环 0 失败**（流 1,258,944,777 B）；I422 627,084,216 B = **4.0884 bpp**、YUVA422P 631,860,561 B = **4.1195 bpp**；ASan/UBSan 5,950 合成 + 54 真实项、aarch64 QEMU 5,950 + 24 项、simd17 AVX2/NEON 各 60,612 块对拍、严格 C99 x86/aarch64 全部 0 失败/零告警；同源聚合单调 I420 < I422 < I444、YUVA420P < YUVA422P < YUVA444P 成立（逐项 436/333/323、442/326/321 如实披露）；422 吞吐短筛 I422/I420 编/解 **0.9788/1.0794×**（≥0.85 达成）、YUVA422P/YUVA420P 0.9476/0.9952×、较 LZ4 省 39.48%/38.74%，无 QOY422 基线。
- **双规范与独立 Python**：QP-spec21（460,831 B，SHA `3dbae3a9…1755bf`）与 QNC3-spec21（557,096 B，SHA `4bac0931…ae4e3ce`）均三路页数=2、A4、哈希闭环 `validation passed`；QP 独立解码交叉 384 编码项 / 385 视图 / 46 手工（19 有效+27 负向）/ 10,500 fuzz；QNC3 504 编码项 / 108 手工（56 有效+52 负向）/ 10,500 fuzz；C/Python 接受性/长度/FNV 哈希/错误码全部一致 `errors=[]`。**发现版本冲突**：QNC3-spec21 与旧 QNC3-spec16 共用 `QNC3` magic 与 flags `0x01/0x15` 但语法不同（tag15 vs ESCAPE3、kind10 yconst、行首 LEFT、am3 mask、RGB profiles 等），旧文档/解码器不得用于本扩展流；终版须版本化或改名。
- **独立复核（round21-verify）**：SHA/计行/编译/字节/性能/规范/fuzz 全部独立复算一致；422 派生来源/公式/1,796 行 SHA/4 布局/11,043,738,294 B、898 回环与单调全量重跑一致；证明未发现正确性、字节等价、计行或规范造假/夸大。**总判：技术证据 PASS（有前提）；正式封板 gate FAIL/未完成**。发现 YUVA vs exp19 0.950/0.958 <0.98 需静默复核、422 短筛噪声大、T2 报告将中位比标为配对、core 有受守卫的 `__builtin_expect`、QNC3 magic 版本冲突、规范交叉脚本由 spec21 自写（非第三方）等。
- **未封板阻断项**：① 正式独占静默 95% CI Gate（含 YUVA/422 下界）未跑；② `wide16` 1,006 原生项全量回环未跑；③ 未集成冻结 `c99ref`、无最终集成/封板文档；④ `strip64`/独立 `rowzero`/SIMT 需实现或记为延后；⑤ QNC3 同名版本冲突需定案；⑥ verify 建议的 `c99ref21_core` 重核单调性、T2 术语修正等收尾。
- **用户 7 条约束现状**：核心标准 750 行 / 7 项 PASS（4:4:4 域）；扩展核 1,382 >1,350 目标但 ≤1,400 止损、按 800/800/44 KiB 三项 FAIL 如实；无正式静默 gate / wide16 / 最终集成；422 派生无 QOY 基线；strip64 未实现；E+ 定位为“主标准 + 可选扩展”。整体仍 **FAIL**。
- **Git**：第 21 轮**尚未提交**；本报告写作时 HEAD `c952ee1` `docs: record twentieth-round commit reference`。本轮尚未执行 `git add`/`commit`/`stage`；提交将包含本报告、README 更新、`research/qoi-next/{round21,c99ref21_core,c99ref21_yuv,qp-spec21,qnc3-spec21,round21-verify}` 与 `research/qoi-next/c99ref21_core.sha256.txt`；§9 留 §Commit 待 lead 补记。

## 1. 流程、pre/post agy 与验收对照

- 本轮 Timeline 为 `tree=tree-7b2472075ffc99a8`（“QOI Next 第21轮：E+ 封板（核心收敛 + 420/422采样Trait）”），tasks=`finalize`；本报告对应共享任务板 **`task-116`**，子任务为 T1 `task-112`（`core21`）、T2 `task-113`（`yuv21`）、双规范 `task-114`（`spec21`）、独立复核 `task-115`（`verify21`）。写入范围仅 `docs/qoi-next-validation-21.md` 与 `research/qoi-next/README.md`；各子任务只写各自目录与对应 ignored `bin/qoi-next-research/build-*`；`exp19_rgb/`、`exp19_yuv/`、`exp20_unified/`、`exp20_sampling/`、`perf14/`、`third_party/`、`tools18/`、`bin/data/` 保持只读；未执行 `git add`/`commit`/`stage`；未启动正式静默窗口。起跑时工作树 HEAD 为 `c952ee1` `docs: record twentieth-round commit reference`，第 21 轮内容尚未提交。
- **用户第 20 轮后确认与问题**：（1）4:2:0 上采样成 4:4:4 进像素核压缩率不达标（exp20_sampling 实测 I420 +53.41%、91/350 胜、速度 0.51×），**按方案 E+ 走**；（2）**“420 和 422 是否可以使用同一套算法，不同的采样 trait 来实现？”**
- **迭代前讨论**：`gemini-4-neon-xhigh`，conversation **`142c6fce-90ef-4aa9-abc0-78c8e96d1211`**；提示词与响应保存于 [pre_round21_prompt.md](../research/qoi-next/round21/agy/pre_round21_prompt.md)、[pre_round21_response.md](../research/qoi-next/round21/agy/pre_round21_response.md)，另有 `pre_round21_result.json`、`pre_round21_agy.log`、`pre_round21_stderr.log`。
- **预讨论要点**：块核**只做 4:2:0 与 4:2:2**（4:4:4 坚决留像素 Trait 核，避免两套互不兼容 4:4:4 码流）；16 样本单分量块核完全采样无关，仅 4 处差异（行组 32×2 vs 32×1、420 4 B 头 vs 422 3 B 头、4 块 vs 2 块 Alpha 子头、flags 0x01/0x15 vs 0x41/0x55）；422 用 RGB 确定性派生 449 项（严格区分“无损正确性”与“有损素材来源”）、禁止 I420 垂直复制、不设虚假 QOY422 对比，以同源单调 I420<I422<I444 + LZ4 参考 + 吞吐下限验收；扩展核目标 ≤1,350 counted、止损 ≤1,400；E+ 五轨 T1–T5 与硬门禁。
- **迭代后交叉验收**：`gemini-4-neon-xhigh`，conversation **`e4d4e8b8-3af4-4d3e-9565-98b6868c1d36`**；提示词与响应保存于 [post_round21_prompt.md](../research/qoi-next/round21/agy/post_round21_prompt.md)、[post_round21_response.md](../research/qoi-next/round21/agy/post_round21_response.md)，另有 `post_round21_result.json`、`post_round21_agy.log`、`post_round21_stderr.log`。
- **后验收要点**：T1/T2 达到代码冻结送检静默 Gate 标准；420/422 共享采样 Trait 可行性已被实测证明（4 处差异与 pre 完全吻合）；扩展核 1,382 ≤1,400 止损、不触发“回退仅 4:2:0”；源审计确认 16 样本主干采样无关；建议第 21 轮完成 spec/verify 后先提交 RC，第 22 轮独占静默 95% CI gate + wide16 全量 + 终版封板；`strip64` 不强塞 750 行核心，规范严守 `model∈{0,1}`、条带并行列外层可选/未来扩展；需同步规范与 Python 解码器对齐 422 am=2 `n1==0`/420 am2 保留位，verify 重核单调性改用冻结的 `c99ref21_core`。
- **范围与缺口**：本轮完成 T1、T2、QP/QNC3 双规范与独立复核；**未跑** `wide16` 1,006 原生项、正式独占静默 95% CI Gate、完整 `c99ref` 集成、`strip64`/独立 `rowzero`/SIMT 实现或对拍、422 全 449 项计时；未测 Clang/MSVC/32 位/大端。所有性能数字为短筛，不能作为最终封板证据。

### 1.1 预讨论验收清单与实测对照

| 验收项（pre-round21） | 实测（短筛/原型） | 判定 |
|---|---|---|
| 420/422 共用块核、仅采样 trait 切换；4:4:4 留像素核 | T2 单头 `qoi_yuv.h`；`sy∈{2,1}` 编译期特化、热路径零运行时 sy 分支；420 506 项 diffs=0；422 898 项回环 0 失败 | **PASS（结构/正确性）**；行数超目标 |
| 扩展核 ≤1,350（目标）、止损 ≤1,400；0 压行/0 逗号 | **1,382**（超 32）、≤1,400；分号 916、bytes 58,033；0 压行、0 逗号、>120=1、>140=0；800/800/44KiB 三项硬检 FAIL | **部分 PASS（止损线内保留，须明示）** |
| 420 零回退：506 项 diffs=0、双向交叉、速度 ≥0.98× exp19 | 506 项 diffs=0、713,096,861 B、双向 0 失败；I420 中位比 1.010/1.090（按轮配对 1.0015/1.1169）；YUVA 中位比 0.950/0.958（按轮 0.9574/0.9581） | **正确性 PASS；I420 PASS；YUVA 速度未证** |
| 422 派生素材（449 项、冻结公式、SHA 清单）+ 全量回环 | 292 rgb24+157 rgba32=449（404 唯一 id）；BT.601 + 水平 2×1 盒平均；4 布局 11,043,738,294 B；1,796 行 SHA；898 项回环 0 失败、1,258,944,777 B | **PASS（非原生，已标注）** |
| 同源单调 I420<I422<I444（YUVA 同）；422 吞吐 ≥0.85× I420；省 LZ4 ≥30% | 聚合严格单调（522.14 M < 627.08 M < 958.36 M；YUVA 同）；I422/I420 短筛 0.9788/1.0794；I422 省 LZ4 39.48% | **聚合 PASS；吞吐短筛待静默** |
| 422/420 ASan/UBSan、aarch64 QEMU、AVX2/NEON 60,612 块对拍 | 合成 5,950 + 真实 54 项 0 失败；QEMU 5,950 + 24 项 0 失败；AVX2/NEON 各 60,612 块 0 失败；严格 C99 x86-64/aarch64 零告警 | **PASS** |
| T1 5 头→1–2 头 ≤750、7/7 PASS；RGB 解码回退 ≤3%；I444 短游程 | 2 头 750/357/32,552、7/7 PASS；RGB 解码 vs exp19 配对 1.018（中位 1.025）、instr 10.87→10.33；I444 解码 instr 15.54→13.04、MB/s 511.05 | **PASS（短筛）** |
| 双 2 页 PDF + 独立 Python 解码 + 各 ≥10k fuzz | QP 460,831 B / QNC3 557,096 B 均 2 页 A4；QP 384 编码/385 视图/46 手工/10,500 fuzz；QNC3 504/108/10,500；`errors=[]` | **PASS（含 QNC3 版本冲突披露）** |
| wide16 1,006 + 正式静默 95% CI Gate + 集成/封板文档 | 未执行；所有计时为 3×80 ms 短筛 | **未验（第 22 轮）** |

## 2. T1 c99ref21_core：4:4:4 统一 Trait 核心封板

### 2.1 交付、SHA 与行数

| 文件 | 作用 | counted | 分号 | bytes |
|---|---|---:|---:|---:|
| `qoi_unified.h` | 公共 API、容器解析、共享 layout hook 组、8 个 trait×布局实例化、公共入口 | 503 | 205 | 22,677 |
| `qoi_unified_core.h` | 唯一一套 QOI-Plus 单遍核心模板（encode+decode，末尾清除本实例 trait 宏） | 247 | 152 | 9,875 |
| **合计** | | **750** | **357** | **32,552** |

- `tools18/count_lines18.py` 组合预算 **7/7 PASS**：counted 750 ≤800（目标 ≤750）、分号 357 ≤800、bytes 32,552 ≤45,056、逗号串行 0、>140 行 0、>120 行 0、≥3 分号行 0；无压行。本报告写作时复跑 `python -B research/qoi-next/c99ref21_core/count_lines.py` 结果一致（见 §8）。
- 5 头（exp20 的 `qoi_unified.h`/`qoi_unified_core.h`/`qoi_unified_reset.h`/`qpu_dec_packed.h`/`qpu_dec_pos.h`，748/339/34,528）收敛为 **2 头**（+2 counted、+18 分号、−1,976 B），删除 reset/指针 hook 文件；模板仍只写一份、被 include 8 次生成 16 个静态特化函数。
- 关键 SHA-256（与 `results/logs/sha256.txt` 一致，本报告写作时复算）：

| 文件 | SHA-256 |
|---|---|
| `qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` |
| `qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` |
| `exp19_rgb/qoi_plus.h`（只读基线） | `e6dc7c2772562679c0917b35c08516bcdee229f88d92d0f9e29cf35dc619048c` |

### 2.2 收敛与修复

- **共享 layout hook 组**：紧排 RGB/RGBA、平面 I444/YUVA444P、通用 view 各一套 hook；组内 trait 实例复用，组边界与文件末 `#undef` 清空；核心末尾只清每实例 `QPU_ENC_FN/DEC_FN/CH/YUV/INIT`。Trait 切换仍在编译期（`QPU_CH` 3/4、`QPU_YUV` 选绿相对变换/恒等变换与 INIT、`pa` 常量折叠），无运行时分支。
- **修复 RGB 解码回退**（第 20 轮封板 P0）：紧排解码强制内联进公共入口 + `QP_LIKELY(b0 < 0x40)` 使 INDEX 分支恢复 fallthrough；解码核心移除每像素 `x` 计数，改惰性行边界（`row_end`）；反汇编核对热路径指令序列与 INDEX fallthrough 恢复。
- **平面短游程**：`qpu_planar_fill/upcopy` 对 n≤8 使用内联逐字节循环（`volatile` 目标写抑制 GCC 自动向量化膨胀），n>8 仍 memset/memcpy；I444/YUVA444P 解码 `instr/B` 各降约 16%。
- **通用 view 解码**：`qpu_view_load_xy/store_xy/...` 改增量 `(x,y)`，仅行回绕做除法；**编码仍按 `pos/w` 每像素取 x/y（非热路径，未承诺性能）**。
- **容器/API 不变**：`QP` 12 B、channels 3/4、model 0=RGB/1=YUV444、LE32 W/H；`qpu_encode/decode`、`qpu_encode_planar444/decode_planar444`、`qpu_encode_view/decode_view` 签名/语义不变；RGB/RGBA 流与 exp19 完全兼容。
- **strip64 未纳入**：counted 已恰好 750，`model` 字节仍只接受 0/1 并拒绝 >1；无 SIMD/多线程。

### 2.3 正确性

- 严格 C99（`-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror`）x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 的 TU、单测、插件、yuvbench 均 0 告警；未用 Clang/MSVC/32 位/大端验证。
- `tests_qpu.c`：O2 **checks=28,351 failures=0**；ASan+UBSan **28,351/0**；aarch64 静态二进制经 QEMU（binfmt qemu-aarch64 10.2.3、`QEMU_CPU=cortex-a76`）**28,351/0**。
- 单测覆盖：29 尺寸 × 4 trait × 11 模式 = 1,276 回环；截断/尾随/容量/保留 `0xFD`/3 通道 Alpha 算子/越界 RUN/UP_RUN/view 非法参数等负向；30 种紧排通道排列（RGB 6 + RGBA 24）× 3 模式与快速路径逐字节一致；带 padding 平面、YV24、NV24/NV42、打包 YUV/YVU、AYUV、NV24+A 等 4:4:4 视图编码流与快速平面流一致、padding 哨兵未改写、NV24/YUVA 与快速平面 API 互相解码通过；手工语义锚点全部通过。
- **真实 RGB/RGBA 256 项**（6 manifest：RGB 71 + RGBA 185）：`qpu21` 与 `qoi_plus19` 双向交叉解码 0 失败；逐字节 **diffs=0**，RGB 457,278,833 B + RGBA 46,838,841 B = **504,117,674 B** 双侧一致；逐项 SHA-256 相同。压缩率与 exp19 完全一致（RGB 71/71 −10.803%、RGBA 184/185 −25.761%，唯一负项 `r10a50` +72 B；合计 −12.442%）。
- **真实 I444/YUVA444P 74 项**（39 个真实 I420 + 35 个真实 YUVA420P 经最近邻色度上采样，非原生 4:4:4）：回环 0 失败、NV24/AYUV 视图一致性 0 失败。

| 组 | 项数 | raw 4:4:4 bytes | 码流 bytes | B/px | 同字节 QOI RGB 参考 | 同字节 QPU RGB 参考 |
|---|---:|---:|---:|---:|---:|---:|
| I444（来自 I420） | 39 | 294,709,665 | 69,716,832 | **0.70968** | 92,591,356 | 74,607,892 |
| YUVA444P（来自 YUVA420P） | 35 | 132,049,124 | 18,328,572 | **0.55520** | 26,728,546 | 19,617,798 |

- 同字节 QOI/QPU RGB 参考是把相同交错字节按 RGB/RGBA 模型编码（不同模型，仅同字节量级参考）；**无上游 YUV444 基线**，不能据此宣称相对 QOY3/QOY4 或任何 YUV444 实现的优势。

### 2.4 性能短筛（非最终；CPU11、public、3×80 ms、20 ms warmup、seed 1607）

环境：Intel i9-9900K（WSL2，Linux 6.18.58.1），GCC 16.2.1，`-O2` 标量、无 `-march=native`；`hw_ok=True`、CPU11；短筛开始 loadavg 1.98/1.68/1.10（有并行负载）。**非最终、无 95% CI。**

| manifest | label | op | MB/s 中位 | instr/B | cyc/B | 配对 vs QOI | 配对 vs exp19 |
|---|---|---|---:|---:|---:|---:|---:|
| rgb_strat | qoi_c | encode | 366.65 | 18.31 | 10.46 | — | — |
| rgb_strat | qoi_c | decode | 507.81 | 12.77 | 7.58 | — | — |
| rgb_strat | qoi_plus19 | encode | 392.96 | 16.68 | 9.39 | 1.089 | — |
| rgb_strat | qoi_plus19 | decode | 613.50 | 10.87 | 6.26 | 1.232 | — |
| rgb_strat | **qpu21** | encode | **411.32** | 16.70 | 8.94 | **1.122** | **1.071** |
| rgb_strat | **qpu21** | decode | **628.81** | **10.33** | 6.46 | **1.238** | **1.018** |
| rgba_strat | qoi_c | encode | 852.62 | 9.48 | 4.23 | — | — |
| rgba_strat | qoi_c | decode | 1,438.63 | 5.29 | 2.63 | — | — |
| rgba_strat | qoi_plus19 | encode | 1,605.13 | 4.15 | 2.23 | 1.910 | — |
| rgba_strat | qoi_plus19 | decode | 2,096.35 | 2.67 | 1.78 | 1.458 | — |
| rgba_strat | **qpu21** | encode | **1,753.66** | 4.15 | 2.27 | **1.987** | 0.984 |
| rgba_strat | **qpu21** | decode | **2,308.92** | **2.52** | **1.67** | **1.585** | **1.101** |

| 项 | 目标 | 配对 | 中位 | 判定 |
|---|---|---:|---:|---|
| RGB 编码 vs QOI | ≥1.05× | 1.122 | 1.122 | 达标 |
| RGB 解码 vs QOI | ≥1.05× | 1.238 | 1.238 | 达标 |
| RGB 编码 vs exp19 | ≥0.97×（目标 ≥0.99/1.00） | 1.071 | 1.047 | 达标 |
| RGB 解码 vs exp19 | ≥0.97×（目标 ≥0.99/1.00） | 1.018 | 1.025 | 达标 |
| RGBA 编码 vs QOI | >1.70× | 1.987 | 2.057 | 达标 |
| RGBA 解码 vs QOI | >1.45×（≥exp19） | 1.585 | 1.605 | 达标 |
| RGBA 编码 vs exp19 | ≥0.97× | 0.984 | 1.093 | 达标（短筛噪声；instr 持平 4.147） |
| RGBA 解码 vs exp19 | 持平/反超 | 1.101 | 1.101 | 达标 |

- RGB 解码修复证据：instr/B **10.326 vs 10.867（−5.0%）**；exp20 的 0.934–0.971 配对升至 1.018/1.025；独立复测 5 次解码配对 0.988–1.038、按轮配对中位 1.001。
- 未消除波动：RGBA 编码配对 0.984（中位 1.093）、RGB 解码短筛仍有 ±3–5% 噪声；需静默 gate 定论。RGBA 解码纠偏口径为 ≥exp19（约 >1.45× QOI），不追旧 >1.5×。

| 模型 | label | op | MB/s 中位 | instr/B | cyc/B | 流字节 |
|---|---|---|---:|---:|---:|---:|
| I444 | **qpu_i444** | encode | **387.88** | 19.40 | 10.09 | 7,568,870 |
| I444 | **qpu_i444** | decode | **511.05** | **13.04** | **7.53** | 24,883,200 |
| I444 | qpu_rgb_ref（同字节 RGB 模型） | encode/decode | 388.01 / 467.05 | 18.35 / 12.01 | 10.25 / 8.13 | 8,484,384 / — |
| I444 | qoi_rgb_ref（同字节 QOI RGB） | encode/decode | 343.80 / 459.88 | 19.49 / 13.54 | 11.03 / 8.57 | 10,950,028 / — |
| YUVA444P | **qpu_yuva444p** | encode | **539.54** | 14.88 | 7.25 | 3,511,067 |
| YUVA444P | **qpu_yuva444p** | decode | **732.80** | **10.00** | **5.02** | 19,440,000 |
| YUVA444P | qpu_rgb_ref（同字节 RGBA 模型） | encode/decode | 716.25 / 870.85 | 10.20 / 7.38 | 5.47 / 4.70 | 3,579,890 / — |
| YUVA444P | qoi_rgb_ref（同字节 QOI RGBA） | encode/decode | 506.29 / 745.29 | 14.92 / 9.65 | 7.52 / 5.39 | 4,246,943 / — |

**旧/新交错消融**（`results/planar_ablation.json`；old = exp20_unified，new = 本轮；同一 raw 夹具、CPU11、3×80 ms，非最终）：

| 模型 | 方向 | old instr/B | new instr/B | old cyc/B | new cyc/B | old MB/s | new MB/s |
|---|---|---:|---:|---:|---:|---:|---:|
| I444 | encode | 19.3982 | 19.3982 | 10.55 | 9.79 | 377–387 | 389–409 |
| I444 | decode | 15.5391 | **13.0375** | 9.00 | **7.45** | 419–424 | **525–573** |
| YUVA444P | encode | 14.8776 | 14.8776 | 7.21 | 7.54 | 519–531 | 527–533 |
| YUVA444P | decode | 11.9038 | **9.9954** | 5.86 | **5.15** | 640–643 | **743–796** |

- I444 decode 511.05 略低于设计参考线 550 MB/s（非强制）；但 instr/cycles 明显改善、低负载交错达 525–573；夹具不同（4K 自然图 vs 2700×1800 alpha 图），两者 MB/s 不可横比；I444 与 YUVA444P 的 QOI/QPU 参考均为不同模型。

## 3. T2 c99ref21_yuv：4:2:0/4:2:2 共用采样 Trait 扩展块核

### 3.1 交付、身份与行数

- **EXPERIMENTAL_EXTENSION_CORE**：可选子采样扩展块核（4:2:0 + 4:2:2），**不是 800 行主标准的一部分**；4:4:4 明确不纳入本块核（仍由 T1 像素 Trait 核覆盖）。
- 单头 `qoi_yuv.h`（API 由 exp19 的 `qoi_yuv_api.h` 合入），SHA-256 **`7b226b677cf36720010e69f5dabf3383b211a169de6bdccda7b560b15458b426`**，58,033 B；exp19 基线 `qoi_yuv.h` `6565ca366241eeddb267df4a9928a3af6ccd95ae29ab7a4e372e0259831b6200`、`qoi_yuv_api.h` `eee6fac37d7d12d40475c73056b536aacd8e41ead49e7d2ada09a9863e127cfb` 未修改。

| 指标 | 实测 | 目标/止损 | 判定 |
|---|---:|---|---|
| counted lines | **1,382** | 目标 ≤1,350，止损 ≤1,400 | 超目标 32 行，未触止损 |
| physical lines | 1,425 | — | — |
| semicolons | **916** | 参考 ≤800（主标准） | FAIL（扩展核预算如实） |
| bytes | **58,033** | 参考 ≤44 KiB（主标准） | FAIL（扩展核预算如实） |
| >120 字符行 | 1（第 913 行 121 字符） | ≤10 | PASS |
| >140 字符行 | 0 | 0 | PASS |
| 逗号串行 | 0 | 0 | PASS |
| 2+ 语句/分号行（压行） | 0 | 0 | PASS |

- `tools18` 7 项：4 PASS / **3 FAIL（counted>800、分号>800、bytes>44 KiB）**；本报告写作时复跑 `tools18/count_lines18.py research/qoi-next/c99ref21_yuv/qoi_yuv.h` 结果一致（见 §8）。扩展核按任务书以 ≤1,350（止损 1,400）为预算，**不宣称满足 800 行主标准**。
- 超目标原因：为保 420 零回退并避免全 `always_inline` 使 `qy_yuv_decode` 膨胀到 47 KB、解码短筛掉至 0.91–0.94×，420/422 的 `sy` 特化保留 out-of-line 包装器与 exp19 的大 helper 布局，净增约 32 计行；该取舍不触发“回退仅 4:2:0”。

### 3.2 一套块核 + 采样 Trait：仅 4 处差异

- 16 样本 SWAR 块编解码主干（`qn_plan/qn_emit/qn_enc_core/qn_dec16/qn_dec_tail/qn_flush_run`）完全采样无关；宏组层通过编译期 `sy∈{2,1}` 经 `qn_encode_420/422`、`qn_decode_420/422` 包装器特化，**热路径零运行时 sy 分支**。

| 差异项 | 4:2:0（`sy=2`） | 4:2:2（`sy=1`） |
|---|---|---|
| 行组几何 | 32×2 = 4Y+1U+1V（YUVA +4A），满组 6/10 块 | 32×1 = 2Y+1U+1V（YUVA +2A），满组 4/8 块 |
| 普通组头（kind 00/11） | 4 B（2b kind + 6×5b 字段） | **3 B**（bits0..1 kind，4 个 5b 字段位于 bits 2/7/12/17；bits22..23 必须 0，解码非 0 拒绝） |
| Alpha 子头 | exp19 四码：am0 1B UP / am1 2B CONST / am2 3B 四块 / am3 2B mask+1..2 块；新增 am2 bits22..23 保留位校验 | 三码：am0 1B UP / am1 2B CONST / am2 2B 两块（bits2..6/7..11，bits12..15=0 且 n1=0 时右字段=0）/ **am3 1B 单块**（2b am+1b slot+5b field，slot=1 需 n1>0） |
| 容器 flags | `0x01` I420 / `0x15` YUVA420P | `0x41` I422 / `0x55` YUVA422P |

- 共用 `sx=2`、`cw=ceil(W/2)`、`ngx=ceil(W/32)`、尾组 `pw/n0/n1/nc`、UP 行指针、`kind 01`（跨行零游程）与 `kind 10`（短组）位布局；QNC3 14 B 容器（`QNC3`、flags、hflags=0、LE32 W/H）、`qoi_next_*` API 与错误码不变；新增 `QOI_NEXT_I422=4`、`QOI_NEXT_YUVA422P=5`；内部 `qy_yuv_encode/decode` 的 alpha 参数改为 `unsigned flags`（公共 API 与 420 码流不变）。422 未选槽按 field=0（ZERO/LEFT 前驱）填充，修复 17×3 边界；HALF_FIXED(tag15)/SPARSE2/ESC2/4/SP1/SPS/SP8 保留。
- **420 解码收紧**：仅新增 am=2 头 bits22..23 保留位必须 0；编码器从不输出，合法 exp19 流不受影响（506 项 diffs=0 与反向交叉证明）。

### 3.3 4:2:0 零回退（14 个 perf14 manifests 中的全部 506 个 YUV 项，即 8 个 YUV manifest）

`verify_420.py` 逐项对比 `ref21yuv` 与 `exp19yuv`：

| manifest | items | ref21 = exp19 B | stream diffs | QOY B | LZ4 B |
|---|---:|---:|---:|---:|---:|
| i420_full320 | 320 | 657,297,114 | 0 | 782,840,259 | 1,131,201,503 |
| i420_strat | 25 | 28,747,082 | 0 | 33,749,197 | 48,602,273 |
| new4_i420 | 4 | 536,744 | 0 | 644,203 | 620,164 |
| bear_i420 | 1 | 169,002 | 0 | 170,480 | 179,520 |
| yuva_full119 | 119 | 21,705,875 | 0 | 27,562,904 | 35,591,271 |
| yuva_strat | 32 | 3,697,133 | 0 | 5,573,189 | 6,353,483 |
| new4_yuva | 4 | 722,601 | 0 | 887,706 | 763,908 |
| bear_yuva | 1 | 221,310 | 0 | 228,958 | 245,983 |
| **合计** | **506** | **713,096,861** | **0** | — | — |

- 排序流 SHA-256 双方均为 `dad23a7c86992d4ddf2b3b8e947852b659e32d95d674b0c907e907cd7aa9255d`；**I420 350/350 胜 QOY3**（ties=0、losses=0）；YUVA 156 项与 exp19 字节相同（QOY4 胜负维持原状）；**双向交叉解码 0 失败**（exp19 解全部 506 条 ref21 流、ref21 解全部 506 条 exp19 流）；全部 `own_public_ok=1`。

### 3.4 4:2:2 派生数据（确定性、非原生采集）

- `derive_422.py` 读取 `bin/data/manifest.csv` 的 **292 条 rgb24 + 157 条 rgba32 = 449 项**（404 个唯一 item id，45 个 id 有两种源；派生 id 取 `<item>__<layout>`）。
- 公式沿用 bin/data 冻结的 BT.601 limited-range 整数式：`Y=((66R+129G+25B+128)>>8)+16`、`U=((-38R-74G+112B+128)>>8)+128`、`V=((112R-94G-18B+128)>>8)+128`，clip 0..255；4:2:0 色度 2×2 盒平均 `(sum+2)>>2`；**4:2:2 纯水平 2×1 盒平均 `(sum+1)>>1`，奇宽复制末列**；rgb24 Alpha=255、rgba32 原样；4:2:2 `ch=H`。
- 确定性生成 4 个布局各 449 项：i420 1,840,644,637 B、yuva420p 3,067,709,094 B、i422 2,454,160,053 B、yuva422p 3,681,224,510 B，合计 **11,043,738,294 B**，写 ignored `bin/qoi-next-research/build-c99ref21-yuv/derived/`；`results/derived_422_sha256.txt` **1,796 行** SHA-256（449×4）；派生约 336 s，脚本可完整复现。
- **口径**：RGB 确定性派生数据，**不是原生 4:2:2 采集流**；上游 `qoy.h` 仅有 `RGBA=0`/`YCBCR420A=1`，**无 QOY 4:2:2 模式**，不设“胜 QOY422”的虚假对比；仅以同源单调性与 LZ4 Fast 参考对照。

### 3.5 4:2:2 正确性、跨平台与 SIMD 等价

- **全量回环（O2）**：`real_check` 跑派生 `i422.tsv` + `yuva422p.tsv`，**898 项（449 I422 + 449 YUVA422P）全部 0 失败**，码流合计 **1,258,944,777 B**。
- **字节/bpp**：I422 **627,084,216 B = 4.0884 bpp**（raw 2,454,160,053 B = 16.0002 bpp，压缩 −74.45%）；YUVA422P **631,860,561 B = 4.1195 bpp**（raw 3,681,224,510 B = 24.0002 bpp）；统一像素合计 1,227,064,457。
- **合成/负向**：`tests_c99ref21_yuv` O2 与 ASan/UBSan 各 **checks=5,950 failures=0**（4 格式 × 24 尺寸 × 9 图案；1×1、奇数宽高、31/32/33、47×5、513×11；长 run/重复行；隐藏非零；kind 保留位、3 B 头高 2 位、am=2 高 4 位、am=3 slot1 n1=0、am=0 无上行、截断/尾随、kind3 无 Alpha、kind10 保留位、SPARSE/HALF/ESC 负向；240 随机回环）。
- **真实数据 ASan/UBSan 抽样**：54 项 0 失败（stream 108,163,042 B）。**aarch64 QEMU 实跑**：合成 5,950/0；422 派生样本 24 项/0 失败（14,004 B）；QEMU 仅功能验证、不报性能。
- **严格 C99**：x86-64 gcc 16.2.1 与 aarch64-linux-gnu-gcc 16.2.0 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 的 tests/real_check/plugin 均 0 字节告警。
- **simd17 AVX2/NEON 块语义等价**：60,612 块对拍（x86 AVX2 与 QEMU NEON 各一遍）均 `TOTAL blocks=60612 failures=0 RESULT: PASS`；HALF_FIXED/SPARSE2/ESCAPE2/4 等 tag 与位布局未变。

### 3.6 同源单调性（449 项；I444/YUVA444P 用 exp20_unified 只读核）

| 格式 | 总字节 | bpp |
|---|---:|---:|
| I420 | 522,141,951 | 3.4042 |
| I422 | 627,084,216 | 4.0884 |
| I444 | 958,362,300 | 6.2482 |
| YUVA420P | 526,627,097 | 3.4334 |
| YUVA422P | 631,860,561 | 4.1195 |
| YUVA444P | 965,086,381 | 6.2920 |

- **聚合严格单调成立**：I420 < I422 < I444（522.14 M < 627.08 M < 958.36 M）；YUVA420P < YUVA422P < YUVA444P（526.63 M < 631.86 M < 965.09 M）。I422 比 I420 多 **+20.10%**、比 I444 少 **34.57%**；YUVA422P 比 YUVA420P 多 **+19.98%**、比 YUVA444P 少 **34.53%**。
- **逐项并非全单调（如实披露）**：i420<i422 **436/449**、i422<i444 **333/449**、联合 **323/449**；yuva420p<yuva422p **442/449**、yuva422p<yuva444p **326/449**、联合 **321/449**。验收口径为同源聚合严格单调。
- 注：I444/YUVA444P 码流由只读 `exp20_unified` 统一核生成；post/verify 建议第 22 轮改用冻结的 `c99ref21_core` 重核单调性（两轮 74 项真实回环码流 69,716,832 / 18,328,572 B 一致，但同版本重跑仍列为核对项）。

### 3.7 吞吐短筛（非最终；CPU9 public 3×80 ms + 20 ms warmup，seed 1607）

- **420**（`results/timing_i420_strat.json`、`timing_yuva_strat.json`；loadavg 0.38–0.52）：

| suite | label | op | MB/s | instr/B | cyc/B | 比值 |
|---|---|---|---:|---:|---:|---|
| i420_strat | ref21yuv | enc / dec | 445.24 / 759.91 | 18.38 / 10.85 | 9.28 / 5.28 | vs exp19 中位比 **1.010 / 1.090**（按轮配对 1.0015 / 1.1169）；vs QOY3 1.124 / 1.448 |
| i420_strat | exp19yuv | enc / dec | 440.76 / 697.10 | 18.23 / 10.78 | 9.22 / 5.49 | — |
| i420_strat | qoy_e2e | enc / dec | 396.15 / 524.75 | 19.33 / 17.00 | 10.32 / 7.86 | — |
| yuva_strat | ref21yuv | enc / dec | 903.92 / 1,650.31 | 8.17 / 4.52 | 4.18 / 2.38 | vs QOY4 1.164 / 1.992；**vs exp19 中位比 0.950 / 0.958（按轮 0.9574 / 0.9581）<0.98，待静默复核** |
| yuva_strat | exp19yuv | enc / dec | 951.61 / 1,722.48 | 8.31 / 4.49 | 4.23 / 2.31 | — |
| yuva_strat | qoy_e2e | enc / dec | 776.24 / 828.51 | 12.25 / 9.50 | 5.37 / 4.82 | — |

- YUVA 对 exp19：instr/B 编 8.17 vs 8.31（更优）、解 4.52 vs 4.49（+0.7%），cycles/B 编 4.18 vs 4.23、解 2.38 vs 2.31（+3%）；同轮 exp19 MB/s 各轮波动 906–1,020 / 1,709–1,843，T2 报告判断为共享机短筛噪声，需正式静默窗口复核；**未复核前不可宣称 YUVA 零回退**。T2 任务书的硬线为 I420→exp19 ≥0.98 与 YUVA→QOY4 1.10/1.75，均已达成；pre-round 的“420 速度 ≥0.98×”是否覆盖 YUVA 需 lead/用户明确口径（verify §6）。
- 420 对照：中位比 ref21/QOY3 1.124/1.448（≥1.05/≥1.35 达成）；YUVA/QOY4 1.164/1.992（≥1.10/≥1.75 达成）；I420 instr/B 18.38 vs exp19 18.23（+0.8%，<2% 止损）。

- **422**（`bench.py 422`，449 项派生集中按 30 类 round-robin 选 **102 项**；i422 raw 80,804,225 B、像素 40,399,915；public API 整图调用 + 系统 liblz4 `LZ4_compress_fast(accel=1)`/`LZ4_decompress_safe`；loadavg 约 0.4–0.6）：

| 格式 | codec enc MB/s | codec dec MB/s | LZ4 enc MB/s | LZ4 dec MB/s | codec bpp | LZ4 bpp | 相对 LZ4 省 |
|---|---:|---:|---:|---:|---:|---:|---:|
| I420 | 631.20 | 988.84 | 976.14 | 4,066.29 | 2.1975 | 3.5485 | 38.07% |
| I422 | 617.84 | 1,067.39 | 1,007.75 | 4,259.01 | 2.6792 | 4.4270 | **39.48%** |
| YUVA420P | 892.79 | 1,485.66 | 1,374.35 | 5,516.86 | 2.3355 | 3.7311 | 37.40% |
| YUVA422P | 845.98 | 1,478.59 | 1,384.97 | 5,655.39 | 2.8237 | 4.6096 | **38.74%** |

- 比值：**I422/I420 编 0.9788×、解 1.0794×**（目标 ≥0.85× I420 达成）；**YUVA422P/YUVA420P 编 0.9476×、解 0.9952×**；I422/LZ4 编 0.6131×、解 0.2506×（LZ4 解码为 memcpy 级速度；LZ4 仅作参考，不跨采样对比 QOY）。
- 仅 102 项子集、非静默、无 95% CI，未对全 449 项计时；verify 独立重跑噪声大（首次 I422 0.586× I420，随后 1.0–1.25×），正式封板须静默窗口复核 I422/YUVA422P 相对 I420/YUVA420P 的吞吐下界。

### 3.8 对用户问题的直接回答与诚实口径

**可以：4:2:0 与 4:2:2 可使用同一套块核算法，只通过采样 Trait 切换。** 实测依据：单一 16 样本块核复用全部编解码主干；采样 Trait 仅 4 处（行组、普通组头、Alpha 子头、容器 flags）；4:2:0 保持 506 项逐字节零回退、I420 350/350 胜 QOY3；4:2:2 898 项回环/ASan/UBSan/QEMU/SIMD 对拍全过、聚合压缩单调、吞吐 0.95–1.08× 4:2:0、较 LZ4 省约 39%。**同时必须诚实说明**：① 422 为 RGB 派生 449 项，非原生 4:2:2 采集；② QOY 无 4:2:2 模式，无 QOY422 基线，不宣称胜率；③ 聚合单调成立但逐项非全单调（436/333/323、442/326/321）；④ 扩展核 1,382 行/916 分号/58 KB，按主标准 800 行口径如实 3 项 FAIL，仅为 ≤1,400 止损的可选扩展；⑤ YUVA vs exp19 短筛 0.95–0.958 倍待静默复核。

## 4. spec21：QP / QNC3 双规范与独立解码

### 4.1 QP-spec21（主标准 4:4:4）

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `QP-spec.pdf` | 2 页 A4 PDF（460,831 B） | `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` |
| `QP-spec.md` | 规范正文（13,624 B） | `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5` |
| `BUILD_INFO.json` / `validation.json` | 哈希/页数/校验记录 | 见目录 `SHA256SUMS.txt` |
| `qp_decode.py` / `crosscheck_qp.py` / `crosscheck_results.json` | 独立 Python 解码器与交叉/fuzz | `da7fa196…cf558` / `14248316…2ed49` / `f169f07f…6de66` |

- **PDF 校验**：pypdf / PyMuPDF / 原始 `/Type /Pages /Count` 三路页数均为 **2**；每页 A4 594.96×841.92 pt（±0.2）；最小字号 **8.63pt**（正文 8.6pt、表格 7.4pt，均 ≥7.0pt）；哈希闭环（`BUILD_INFO` 的 md/html/pdf SHA 与当前文件一致、`source_header_sha256` 与 `qoi_unified.h` 一致）`validation passed`；161 个 markdown 代码跨度全部在 PDF 抽取文本逐字出现；8 个锚点向量经 C+Python 双解码。
- **覆盖**：`QP` 12 B 容器（`QP`、channels 3/4、model 0=RGB/1=YUV444、LE32 W/H、`W·H≤400000000`、恰好消费载荷）、逻辑像素 `uint32_t` 与字节序、Trait 表（颜色变换/INIT/通道/位宽/哈希/AVG 预测）、10 类算子（INDEX64/DIFF/LUMA/WIDE_LUMA/RUN/UP_RUN/LUMA_A/OP_A/RGB/RGBA）与拒绝 `0xFD`/3 通道 Alpha 算子、紧排/平面/view 契约与边界、参考编码选择（E）、8 行锚点。**`strip64` 明确未定义**（`model` 仅 0/1，≥2 拒绝）。
- **独立 Python 解码 + 交叉**：C harness 直接 include `qoi_unified.h` 调公开入口，`crosscheck_results.json` `ok=true`、`errors=[]`：

| 项 | 数量 | 结果 |
|---|---:|---|
| 编码用例（4 模型 × 12 尺寸 × 8 图案） | 384（各 96） | C 回环 384/384，Python 输出 384/384 逐字节一致，头字段一致 |
| 视图编码（5 布局 × 77） | 385 | 视图流与紧排/平面流 385/385 逐字节相同；Python 解码一致 |
| 视图解码（5 布局 × 77） | 385 | 输出 385/385 一致；填充哨兵 385/385 保持；返回 W·H·ch |
| 手工向量 | 46（19 有效 + 27 负向） | 接受/拒绝与 C 一致；有效输出 19/19 一致 |
| Fuzz（变异/截断/随机） | 10,500 | 跳过 197（合法头但输出 >64 MiB，两侧一致跳过）；接受 738、拒绝 9,565；接受性/长度/FNV-1a64 一致；`errors=[]` |

- 编码流算子覆盖：INDEX 1,373、DIFF 688、LUMA 5,721、WIDE_LUMA 893、RUN 583、UP_RUN 137、LUMA_A 3,100、OP_A 16、RGB 9,350、RGBA 7,189（10 类全覆盖）。
- 边界：规范是语法+D 语义，§6 编码选择 E 仅作兼容性说明；不校验编码器最小性；无 strip64/rowzero/多线程/SIMD 规范内容；4:4:4 以外采样不在本文。

### 4.2 QNC3-spec21（可选扩展 420/422）

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `QNC3-spec.pdf` | 2 页 A4 PDF（557,096 B） | `4bac0931c5eb2581fd8a62f673e69df89e14d64371256de028eee62dbae4e3ce` |
| `QNC3-spec.md` | 扩展规范正文（19,920 B） | `229a2e67cef8c2d61ae0c35649a9569fbf87a014a249804bbb651e0273f1a52a` |
| `BUILD_INFO.json` / `validation.json` | 哈希/页数/校验记录 | 见目录 `SHA256SUMS.txt` |
| `qnc3_decode.py` / `crosscheck_qnc3.py` / `crosscheck_results.json` | 独立 Python 解码器与交叉/fuzz | `90d0cb95…54203` / `f9f28c97…57162` / `5c85ab83…6d30fa` |

- **PDF 校验**：三路页数均为 **2**；每页 A4 594.96×841.92 pt（±0.2）；最小字号 **8.05pt**（正文 7.6pt、表格 6.9pt，均 ≥6.8pt）；哈希闭环 `validation passed`；193 个代码跨度全部出现；8 个锚点十六进制向量 + 9 个锚点手工用例经 C+Python 双解码。
- **覆盖**：`QNC3` 14 B 头（`QNC3`、format flags、hflags=0、LE32 W/H）、四 profile（I420 0x01 / YUVA420P 0x15 / I422 0x41 / YUVA422P 0x55）、raw 布局与尺寸、`qoi_next_*` API 与先报先得错误顺序、恰好消费载荷；共享 n 样本块（ZERO/FIXED/SPARSE1/SPARSE-SMALL/SPARSE8/SPARSE2/ESCAPE2/4/**HALF_FIXED tag15**，明确 tag15 不是 ESCAPE3）；420/422 几何与 4 B/3 B 组头；kind 0/1/2/3（跨行零游程、短组、保留位、无 yconst）；420 四码 A 子头（am=2 bits22..23=0、am=3 mask≠0/k≤2）、422 三码 A 子头（am=2 bits12..15=0 且 n1=0 右字段=0、am=3 1B 单槽、未选槽 field=0）；严格失败/必须接受汇总；8 行锚点。
- **独立 Python 解码 + 交叉**：`crosscheck_results.json` `ok=true`、`errors=[]`：

| 项 | 数量 | 结果 |
|---|---:|---|
| 编码用例（4 格式 × 14 尺寸 × 9 图案） | 504（各 126） | C 回环 504/504，Python 输出 504/504 逐字节一致，头 format/hflags/W/H 一致 |
| 手工向量 | 108（56 有效 + 52 负向/头错误） | C/Python 接受/拒绝一致；有效 56/56 哈希一致；负向错误码逐项一致（含 16 个头错误码） |
| Fuzz（变异/截断/随机） | 10,500 | 跳过 14（合法头但 raw >16 MiB，两侧一致跳过）；接受 765、拒绝 9,721；长度/FNV-1a64/错误码一致；`errors=[]` |
| 描述符 flags 行为 | 4 + 1 | YUVA420P/YUVA422P `flags=1` 接受且流与 flags=0 完全相同；I420/I422 `flags=1`→FLAGS；YUVA `flags=2`→FLAGS |

- 编码/手工覆盖：tag0..15（编码流缺 tag12，手工向量覆盖 tag16/t12、tag9/t12）；kind {0:2639, 1:547, 2:309, 3:1648}；A 子头 am {0:1, 1:395, 2:919, 3:642}；块预测 LEFT 14,621/UP 6,495；跨行游程 LEFT 360/UP 187；overlong/截断/头错误顺序/N=0 字段忽略/HALF_FIXED n=9/n=16/非法 n≤8 与 w>8 等负向。
- 验证中偏差全部在 spec21 自写 Python 解码器（420 A 子头槽 1/3 的 LEFT 基值必须在槽 0/2 解码后读取；修正后通过），**未发现 C99 参考实现与规范 D 规则不一致**。

### 4.3 QNC3 版本冲突（必须向用户披露）

`QNC3-spec21` 与旧 `QNC3-spec16`（`c99ref16/qoi_next.h`）**共用 `QNC3` magic 与 flags `0x01/0x15`，但线格式语法不同**：

| 项目 | QNC3-spec16 / c99ref16 | QNC3-spec21 / c99ref21_yuv |
|---|---|---|
| magic / flags | `QNC3`；0x01/0x15，另有 RGB 0x00/0x24 profile | `QNC3`；0x01/0x15/0x41/0x55，仅四个 YUV profile |
| tag15 | ESCAPE3 | **HALF_FIXED**（无 ESCAPE3） |
| kind10 短组 | 有 `yconst`（bit2 + 6 B 载荷） | 拒绝 bit2、**无 yconst** |
| 行首 LEFT 基值 | `(gx||y0)`/`(gx||gy)`，非首行行首继承上一行末像素 | **只用 `gx`**（行首恒为 0） |
| 420 A 子头 am=3 | `mask=0` 且 bits6..7 非零的 k=0 被接受 | `mask==0` 拒绝；新增 k=1 时 bits11..15=0、am2 bits22..23=0 |
| RGB profile | 含 RGB24 0x00 / RGBA32 0x24 | 仅四 YUV profile，其余 flags→FLAGS |

- **结论**：QNC3-spec21 只描述 `c99ref21_yuv`（420 与前身 exp19_yuv 流逐字节一致、422 为新增）；消费方**不得把 spec16 的 QNC3 文档/解码器直接用于本扩展流**（尤其 tag15、kind2 bit2、行首 LEFT）。终版须明确版本化（版本字节/新 magic/改名）或改名区分，并在对外文档写清“可选子采样扩展 QNC3 第 21 轮语法”。

### 4.4 strip64 / rowzero / SIMT 口径

- `strip64` 与独立 `rowzero` **均未实现**：`c99ref21_core` 的 `model` 只接受 0/1 并拒绝 ≥2；`qoi_yuv.h` 的 hflags 必须为 0；`QOI_NEXT_ROW_RUN(1)` 仅在 `qoi_next_encode` 描述符层对 YUVA 接受、不写入码流也不改变载荷；所谓 rowzero 仅是 kind2 LEFT 短组在 gx=0 行首补 0（规范按实现写明）。
- post-neon 建议：不强塞 `strip64` 进已满 750 行的核心；核心规范严守 `model∈{0,1}`，把 64 行条带并行列作**外层可选/未来扩展**；严禁规范写 strip64 而实现拒绝 `model>1`。若第 22 轮要把约束 #6 闭合为“SIMD/SIMT 兼容”，须实现 64 行 strip 复位与多线程/CUDA 端口验证，或在终版明确记为延后/未实现；当前 420/422 块核有 AVX2/NEON 块等价（60,612 块），4:4:4 像素核无块内 SIMD。

## 5. verify21：独立复核结论

- 复核者 agent `verify21`（task-115），不参与 T1/T2 实现；写入范围仅 `research/qoi-next/round21-verify/` 与 ignored `bin/qoi-next-research/build-verify21/`；时间 2026-12-30 17:07–17:30（Asia/Shanghai）；未启动正式静默窗口。复核对象：T1/T2 头、规范、脚本与结果；独立自建 harness/plugin 重编、SHA/计行复算、单测/QEMU/ASan 重跑、256/506 项逐字节、422 派生复算、全量单调重跑、原始数据复算、独立 CPU10 短筛、规范独立重跑。
- **总判：技术证据 PASS（有前提）；正式封板 gate FAIL/未完成。** 未发现正确性、字节等价、计行或规范造假/夸大；所有报告数字可由原始样本复算。

| 项目 | 独立复核结论 |
|---|---|
| 身份/SHA/计行 | **PASS**：关键头 SHA 与报告一致；core 750/357/32,552 与 7/7 PASS 复算一致；yuv 1,382/916/58,033、1 行 >120、0 逗号、0 压行复算一致；3 项硬检 FAIL 与报告一致 |
| 严格 C99 编译 | **PASS**：x86-64 gcc 16.2.1 与 aarch64 gcc 16.2.0 对 core/yuv 测试、real_check、derive422、monotonic444、插件零告警 |
| 单测/QEMU | **PASS**：core x86 28,351/0、ASan+UBSan 28,351/0、aarch64 QEMU 28,351/0；yuv x86 5,950/0、ASan+UBSan 5,950/0、aarch64 QEMU 5,950/0；422 派生 QEMU 24 项/0 失败 |
| 字节等价/交叉解码 | **PASS**：core 256 项 diffs=0、504,117,674 B、双向交叉 0 失败；yuv 506 项 diffs=0、713,096,861 B、双向交叉 0 失败；QOY3 350/350 胜由逐项 CSV 复算一致 |
| 4:2:2 派生/回环 | **PASS**：来源 292 rgb24+157 rgba32=449（404 唯一 id）；公式/SHA/清单/抽样字节复算一致（16/16）；全量 898 项回环 0 失败、1,258,944,777 B |
| 单调性 | **PASS**：独立全量重跑 `monotonic444` 与报告逐项一致；聚合 I420<I422<I444、YUVA420P<YUVA422P<YUVA444P 成立；逐项非全单调如实（436/333/323、442/326/321） |
| 性能声明 | **复算一致，非最终**：core/420/422/I444 所有报告数字可由原始样本复算；独立 CPU10 短筛 instr/B 与报告逐位一致；MB/s 方向总体一致但噪声大；YUVA vs exp19 0.950/0.958 <0.98 如实披露；422 首次大幅偏离、需静默复核 |
| 规范 | **PASS（复核时点）**：两份 PDF 均 2 页 A4、最小字号 QP 8.63pt / QNC3 8.05pt、PDF/MD SHA 与 BUILD_INFO 一致；独立重跑两份 crosscheck 均 `ok=true` 且计数与交付 JSON 完全一致（各 10,500 fuzz） |
| 正式封板 | **FAIL/未完成**：无正式静默 95% CI gate、未跑 wide16 1,006 项、未集成冻结 c99ref；用户 7 条约束整体未闭合 |

### 5.1 独立复算的关键数字与发现

- 独立 CPU10 短筛（同一 qpu21 代码，instr/B 与报告逐位一致；host loadavg ≈1.0–1.7）：

| 项 | qpu21 instr/B | qpu21 MB/s | QOI MB/s | exp19 MB/s | 配对 qpu21/QOI | 配对 qpu21/exp19 |
|---|---:|---:|---:|---:|---:|---:|
| rgb_strat encode | 16.697 | 414.80 | 358.34 | 411.02 | 1.145 | 1.009 |
| rgb_strat decode | 10.326 | 625.55 | 507.05 | 614.47 | 1.216 | 1.033 |
| rgba_strat encode | 4.147 | 1,723.07 | 980.44 | 1,693.86 | 1.815 | 1.056 |
| rgba_strat decode | 2.519 | 2,159.13 | 1,552.86 | 2,133.97 | 1.391 | 1.012 |

- 独立短筛 RGBA 解码 vs QOI 1.391×（<1.45 旧目标，报告 1.585×），但 vs exp19 1.012×；说明短筛波动与“纠偏为 ≥exp19”口径合理，静默 gate 需确认。
- I420/YUVA 独立 CPU10 短筛：I420 ref21/exp19 中位 0.980/0.946、按轮配对 1.083/0.955；YUVA ref21/exp19 中位 0.999/1.005、按轮 1.048/1.005；instr/B 与报告逐位一致；主机 loadavg ≈1.0–1.45，YUVA 0.95 未复现但只能说明噪声大、需正式静默窗口定论。
- 422 独立短筛：首次 I422 358.38/710.75 vs I420 611.53/1,027.76（0.586/0.692×），随后交替重跑 I422/I420 编 0.998–1.245、解 0.972–1.051；422 短筛对主机状态高度敏感，报告 0.9788/1.0794、0.9476/0.9952 尚不稳健。
- **问题清单（verify §6）**：High——无正式静默 gate/95% CI/未跑 wide16/未集成 c99ref；扩展核 1,382 超 1,350 目标 +32 且 3 项硬检 FAIL（须明示）；YUVA vs exp19 0.950/0.958 <0.98（必须明示）。Medium——422 仅派生、无 QOY 基线、短筛噪声大；4:4:4 无 SIMD/多线程/strip；单调性参照用 exp20_unified 而非本轮 core。Low——T2 报告把“中位比”标成“配对”（中位 1.010/1.090 与 0.950；真实按轮配对 1.0015/1.1169 与 0.9574/0.9581）；core 有受 `__GNUC__` 守卫的 `__builtin_expect`（else 回退 `(x)`；yuv 无 builtin，严格“无 builtin”仅对 yuv 成立）；QNC3 PDF 17:22:1x 曾为 3 页（`c3e5…`）后重生成 2 页（`4bac…`）终态一致；crosscheck 夹具/Python 解码器由 spec21 自写、harness 需 `-Wno-unused-function` 才能严格重编。
- **独立重跑规范**：QP `ok=true`、errors=0，encode/decode/roundtrip 384、view encode/decode/pad 385、handcraft 19/46、fuzz 10,500（skipped 197 / accept 738 / reject 9,565）；QNC3 `ok=true`、errors=0，encode/decode/roundtrip 504、handcraft 108（valid 56）、fuzz 10,500（skipped 14 / accept 765 / reject 9,721）；与交付 `crosscheck_results.json` 逐字段一致。

## 6. 用户 7 条约束与 E+ 预算定位

### 6.1 用户 7 条约束审计

| # | 约束 | 第 21 轮事实 | 判定 |
|---|---|---|---|
| 1 | 纯 C99 参考为核心，`third_party/` 上游为基准 | core/yuv 均纯 C99 标量；x86-64/aarch64 严格 C99 零告警，ASan/UBSan/QEMU 全过；压缩/速度以上游 QOI/QOY3/QOY4 为基线；**未集成正式 `c99ref`** | **PASS（原型）；集成未完成** |
| 2 | 每轮性能-压缩率权衡进步，相对上游与上一轮保持帕累托改进 | RGB/RGBA 与 exp19 逐字节等价（diffs=0）；相对 QOI 字节 −10.80%/−25.76%；短筛核心 ≥exp19（RGBA 编配对 0.984 属噪声/中位 1.093）；但 RGB 对非合规 ref16 仍 +14.69%（未达软目标）；YUVA420P vs exp19 短筛中位 0.950/0.958 <0.98；422 相对 I420 吞吐短筛 0.9788/1.0794 但静默未复现；无正式静默 gate | **未证明 / FAIL（待 gate）** |
| 3 | 无需兼容上游；KISS；核心 ≤800 行；spec ≤2 页 PDF | 主核 750 counted ≤750/800、7/7 PASS；扩展核 1,382 >1,350 目标 +32、≤1,400 止损、3 项硬检 FAIL 如实；两份 PDF 各 2 页 A4、字号达标 | **核心+规范 PASS；扩展核为超 800 的可选扩展（需用户明示接受）** |
| 4 | 核心目标：性能-压缩率在 C99 参考上均优于上游 | RGB/RGBA、I420 有正面字节/短筛证据（I420 350/350 胜 QOY3）；YUVA 对 QOY4 沿用既有结果；4:4:4 无上游 YUV 基线、422 无 QOY 基线且仅派生；无静默 95% CI | **部分 / 未结项** |
| 5 | 方向与计划不符时以实际改进为准，文档为初始参考 | 4:4:4 统一 Trait 成立（2 头 750）；420/422 共用采样 Trait 单头实现；4:4:4 不入块核；422 仅派生、无原生采集；strip64/rowzero 未实现且规范明确未定义 | **方向 PASS；范围部分** |
| 6 | 算法兼容 SIMT（CUDA）与 SIMD（AVX2、NEON） | 420/422 块核 AVX2/NEON 60,612 块等价 0 失败；4:4:4 像素核无块内 SIMD；无 strip64/多线程/SIMT 实现或对拍 | **部分 / 未完成** |
| 7 | 无 ARM 设备用 QEMU 验证 aarch64 编译运行，不作性能参考 | core/yuv 均 aarch64 严格编译 + 静态二进制 QEMU 实跑全部单测 0 失败（28,351 / 5,950）；422 QEMU 24 项 0 失败；QEMU 未用于性能 | **PASS** |

### 6.2 E+ 预算定位（不隐藏的通过）

| 组件 | 身份 | counted | 分号 | bytes | 规范 | 按 800/800/44KiB 主标准 |
|---|---|---:|---:|---:|---|---|
| `c99ref21_core`（QP） | **正式主标准**（4:4:4 统一 Trait 核） | **750** | 357 | 32,552 | 2 页 A4，≥7.0pt | **7/7 PASS** |
| `c99ref21_yuv`（QNC3） | **可选扩展**（4:2:0/4:2:2 采样 Trait 块核） | **1,382** | 916 | 58,033 | 2 页 A4，≥6.8pt | **4/7 PASS、3 项 FAIL**（counted/分号/bytes） |
| E+ 合计 | — | 2,132 | 1,273 | 90,585 | 两份 2 页 PDF | 不按合计计门禁 |

- **E+ 整体不满足 800 行约束**：只有正式主标准满足；扩展核超 ≤1,350 目标 32 行、超 800/800/44 KiB 三项硬检，仅以 ≤1,400 止损保留，定位为“**可选、超 800 行的扩展组件**”，不得宣称 E+ 整体 ≤800 行或 ≤1,350 行。
- 必须在对外表述中同时说明：QP 主标准覆盖 RGB24/RGBA32/I444/YUVA444P 与全 4:4:4 布局；QNC3 扩展仅覆盖 I420/YUVA420P/I422/YUVA422P 四个 profile，4:4:4 不在扩展块核；4:2:2 为 RGB 派生、无原生采集；4:2:0 与 4:2:2 共用 16 样本块核，仅 4 处采样 trait 差异。

### 6.3 需用户明确接受的取舍

1. **E+ 扩展核超 800 行与 1,350 目标**：1,382 counted / 916 分号 / 58,033 B，仅 ≤1,400 止损保留；若用户要求“任何组件都 ≤800 行”，则只能回到纯 E（仅交付 QP 主标准，4:2:0/4:2:2 扩展归档）。
2. **YUVA420P vs exp19 短筛 0.95–0.958 <0.98**：T2 任务书硬线仅覆盖 I420；pre-round 的“420 速度 ≥0.98×”是否覆盖 YUVA 需明确。若覆盖，第 22 轮静默 gate 若确认 <0.98，先在 ≤1,400 行内做 1–2 次布局微调，仍不行才回退仅 4:2:0（post 止损线）；否则用户需接受该短筛风险待静默复核。
3. **strip64 / 独立 rowzero / SIMT 延后或未实现**：4:4:4 主核无 strip64、无多线程、无块内 SIMD；扩展块核仅提供 SIMD 块等价；用户约束 #6 当前只能记“部分/未完成”，第 22 轮要么实现并验证，要么正式记为延后。
4. **4:2:2 派生数据、无 QOY 基线**：449 项由 RGB 确定性派生（非原生），不得宣称对原生 4:2:2 或上游 QOY 的优势，只以同源单调与 LZ4 参考表述。
5. **QNC3 版本冲突**：spec21 与 spec16 同名同 flags 不同语法，终版必须版本化/改名；当前对外文档须标明“QNC3 第 21 轮语法”。
6. **其余未变取舍**：4:4:4 RGB 对非合规 ref16 仍 +14.69%（对 QOI −10.80%，r10a50 +72 B）；RGBA 解码口径纠偏为 ≥exp19（>1.45× QOI）；I444 decode 511 MB/s 低于 550 非强制参考线；YUV444/422 无原生数据/无上游基线；通用 view 编码非热路径仍每像素除法；无 Clang/MSVC/32 位/大端验证。

## 7. 限制、风险与第 22 轮封板清单

### 7.1 限制与风险

1. **所有计时非最终**：T1 为 CPU11、3×80 ms、loadavg ≈2；T2 420 为 CPU9、loadavg 0.38–0.52；422 为 102 项子集、loadavg 0.4–0.6；verify 独立 CPU10 短筛 loadavg ≈1.0–1.7；均无锁核独占、无静默窗口、无 95% CI，不能作为 `gate21` 结论。
2. **未封板项**：`wide16` 1,006 原生项（含 133 NV12/NV12A）全量回环未跑；无正式独占静默 95% CI gate；未集成冻结 `c99ref`、无最终集成/封板文档；strip64/rowzero/SIMT 未实现；422 未做全 449 项计时；QEMU 未用于性能。
3. **YUVA 性能未决**：YUVA420P vs exp19 中位 0.950/0.958（按轮 0.9574/0.9581）<0.98；instr/B 更优/近似（编 8.17 vs 8.31、解 4.52 vs 4.49）且 verify 独立短筛未复现 0.95（≈0.999/1.005），但主机负载高，需静默 window 定论。I420 中位 1.010/1.090（按轮 1.0015/1.1169）已满足 ≥0.98。
4. **422 性能/数据边界**：仅 102 项子集短筛，verify 首次重跑 0.586× I420、随后 1.0–1.25×，对主机状态高度敏感；全部为 RGB 派生非原生数据；无 QOY422 基线；不可宣称对原生 4:2:2 或上游优势。
5. **QNC3 版本风险**：spec21 与 spec16 同名、同 flags 0x01/0x15、不同语法（tag15、kind10 yconst、行首 LEFT、am3 mask、RGB profiles）；消费方若误用旧文档/解码器会解析错误；终版必须版本化/改名并在文档中显式区分。
6. **规范与实现的证据边界**：Python 解码器与 crosscheck 由 spec21 自写（非第三方）；verify 独立重编 harness 并重跑计数一致，但不是与本轮无关的全新第三方实现；harness 有未用函数需 `-Wno-unused-function` 才能严格重编；crosscheck 数值结果一致但未逐条核对终版 MD 每个锚点与 crosscheck 的对应（只核 PDF/MD 哈希、2 页 A4、字号与独立重跑结果）。
7. **语言/平台**：core 使用 `__GNUC__` 守卫的 `__builtin_expect`（else 回退 `(x)`）与 `always_inline` 属性守卫，yuv 无 builtin；严格“无 builtin”仅对 yuv 字面成立，守卫下可接受；仅 GCC x86-64/aarch64 小端，未测 Clang/MSVC/32 位/大端；QEMU 仅功能验证；通用 view 编码非热路径仍每像素除法；平面/view 解码由调用方保证缓冲容量/stride/step。
8. **YUV444 单调参照**：I444/YUVA444P 由只读 exp20_unified 统一核编码，非本轮 `c99ref21_core`；verify 建议改用冻结 core 重核（两轮 74 项真实回环码流字节一致，但同版本重跑仍列为第 22 轮核对项）。
9. **报告数据来源**：本报告写作时复算 core 2 头计行（750/357/32,552，7/7 PASS）、yuv 计行（1,382/916/58,033，>120=1，3 项 FAIL）及 7 个关键文件 SHA-256（2 头、yuv 头、2 PDF、2 MD），均与子报告/verify 一致；其余正确性、字节、性能、规范数字引自五份子报告与 agy 记录，未在本报告重跑全部测试与计时。

### 7.2 第 22 轮封板清单

**P0（封板硬阻断）**

1. **独占静默 95% CI Gate**：低负载（loadavg<0.3）、锁核、≥7×120 ms、95% CI 下界；覆盖（a）core RGB/RGBA vs QOI/exp19/ref16（RGB 编/解 >1.05× QOI、vs exp19 ≥0.97×；RGBA 编 >1.70×、解 ≥exp19/>1.45×）；（b）I420/YUVA420P vs QOY3/QOY4 与 exp19（I420 ≥0.98×；**YUVA 口径先明确，若覆盖则 ≥0.98×**）；（c）I422/YUVA422P vs I420/YUVA420P 下界（≥0.85× 项目标、静默复核）；（d）I444/YUVA444P 分层夹具。
2. **全量正确性回归**：`wide16` 1,006 原生项（+133 NV12/NV12A）全量回环；RGB256（diffs=0）、420 506 项（diffs=0）、422 派生 449×2 全回环；ASan/UBSan、aarch64 QEMU、独立 Python ≥10k fuzz 全量复核（本轮已完成双规范 10,500 fuzz 与 422 898 回环）。
3. **冻结参考与集成**：生成正式 `c99ref` 冻结参考头（保留 SHA）；完成最终集成与封板文档（本报告与 README 的终版增补）；若规范/头文件变更，重新三路校验 2 页 A4 与字号并更新 SHA 闭环。
4. **QNC3 版本化/改名**：以版本字节/新 magic/显式改名区分 spec21 与 spec16，同步 spec16 与 spec21 的关系说明，防止解码器误用。
5. **verify 指正项收尾**：YUVA 0.98 口径定案；单调性改用 `c99ref21_core` 重核（或证明等价）；修正 T2 报告“配对/中位”术语；复核规范与 Python 解码器对 422 am=2 n1==0、420 am2 保留位的一致（规范已写明，需最终对照）。

**P1（强建议，闭合约束 #6）**

6. **strip64 / rowzero / SIMT 决策**：要么实现 64 行 strip 复位（字节增量 ≤0.6%、4 线程 ≥2.8×）、rowzero 与 CUDA/SIMT 端口并验证；要么在终版报告与规范中正式记为延后/未实现（当前 QP 规范严守 `model∈{0,1}`，不写 strip64）。
7. **422 全 449 项静默计时**与 I444/YUVA444P 更稳夹具；I444 decode ≥550 参考线仅作参考、不作硬阻断。
8. **清理 crosscheck harness 未用函数**，使其在 `-Werror` 下严格可编；保留 verify 独立重跑脚本便于审计。

**P2（止损，不做）**

9. 不为凑字节重调哈希/位宽/预测器破坏与 exp19 的字节等价；不追 RGBA >1.5× 旧目标；不再试 4:2:0 接口上采样/打包；不追 r10a50 小图过拟合；不把 LZ4 当上游基线；不宣称 422/444 对 QOY 的胜率；不宣称 E+ 整体 ≤800 行。

## 8. 交付物、证据与复现

**主要交付物**

- 本报告 [qoi-next-validation-21.md](qoi-next-validation-21.md) 与 [research/qoi-next/README.md](../research/qoi-next/README.md) 的第 21 轮索引/摘要更新。
- [round21/agy/](../research/qoi-next/round21/agy/)：`pre_round21_prompt.md`、`pre_round21_response.md`、`pre_round21_result.json`、`pre_round21_agy.log`、`pre_round21_stderr.log`；`post_round21_prompt.md`、`post_round21_response.md`、`post_round21_result.json`、`post_round21_agy.log`、`post_round21_stderr.log`。
- [c99ref21_core/](../research/qoi-next/c99ref21_core/)（T1）：`REPORT.md`、`qoi_unified.h`（SHA-256 `b4933bdc…4bcd3f`）、`qoi_unified_core.h`（`a46cbe00…385d231c`）、`qpu_plugin.c`、`tests/tests_qpu.c`、`tests/yuvbench.c`、`bench.py`、`count_lines.py`、`build.sh`、`results/`（`logs/count_lines.txt`、`logs/tests_o2.log`、`logs/tests_san.log`、`logs/tests_a64_qemu.log`、`logs/aarch64.log`、`logs/bench_verify.log`、`logs/bench_bytes.log`、`logs/bench_time.log`、`logs/bench_yuv.log`、`logs/sha256.txt`、`byte_equal.json`、`bytes_summary.{json,csv}`、`bytes_per_item.csv`、`timing.{json,csv}`、`time_runs.json`、`environment.json`、`verify_runs.json`、`yuv444_timing.{json,csv}`、`yuv444_timing_i444.csv`、`yuv444_timing_yuva444p.csv`、`yuv444_selection.json`、`yuv444_environment.json`、`real_yuv444.csv`、`real_yuv444_summary.json`、`planar_ablation.json`）；`../c99ref21_core.sha256.txt`（本目录全部交付文件 SHA 清单）。
- [c99ref21_yuv/](../research/qoi-next/c99ref21_yuv/)（T2）：`REPORT.md`、`qoi_yuv.h`（SHA-256 `7b226b67…458b426`）、`tests_c99ref21_yuv.c`、`real_check.c`、`derive422.c`/`derive_422.py`、`bench_yuv.c`、`bench.py`、`monotonic444.c`、`c99ref21_plugin.c`、`verify_420.py`、`build.sh`、`check.sh`、`results/`（`line_count_header.txt`、`sha256_inputs.txt`、`verify_420.{json,txt}`、`verify_420_items.csv`、`tests_o2.txt`、`tests_san.txt`、`real_o2_422.txt`、`real_san_422.txt`、`tests_aarch64_qemu.txt`、`real_aarch64_qemu_422.txt`、`simd17_equiv_avx2.txt`、`simd17_equiv_neon_qemu.txt`、`derive_422_summary.json`、`derived_422_sha256.txt`、`qemu_422_sample.tsv`、`san_422_sample.tsv`、`bytes_422.json`、`monotonic.csv`、`monotonic_stdout.txt`、`timing_i420_strat.json`、`timing_yuva_strat.json`、`timing_422_summary.json`、`timing_422_subset.json`、`timing_422_subset_ids.txt`、`timing_422_{i420,i422,yuva420p,yuva422p}.{json,txt}`、`logs/strict_compile_*.txt`）。
- [qp-spec21/](../research/qoi-next/qp-spec21/)：`REPORT.md`、`QP-spec.md`（`a1e525cc…d2e2bef5`）、`QP-spec.pdf`（`3dbae3a9…5c1755bf`）、`QP-spec.print.html`、`BUILD_INFO.json`、`validation.json`、`qp_decode.py`、`crosscheck_qp.py`、`crosscheck_results.json`、`build_print.py`、`validate_pdf.py`、`SHA256SUMS.txt`。
- [qnc3-spec21/](../research/qoi-next/qnc3-spec21/)：`REPORT.md`、`QNC3-spec.md`（`229a2e67…f1a52a`）、`QNC3-spec.pdf`（`4bac0931…ae4e3ce`）、`QNC3-spec.print.html`、`BUILD_INFO.json`、`validation.json`、`qnc3_decode.py`、`crosscheck_qnc3.py`、`crosscheck_results.json`、`build_print.py`、`validate_pdf.py`、`SHA256SUMS.txt`。
- [round21-verify/](../research/qoi-next/round21-verify/)：`REPORT.md`、`spec21_qp_results.json`、`spec21_qnc3_results.json`、`qp_cross.log`、`qnc3_cross.log`、`spec21_qp/`、`spec21_qnc3/`、`patch_copies.py`。
- 大型构建物、11 GB 派生 raw、原始流与计时样本位于 ignored `bin/qoi-next-research/build-c99ref21-core/`、`build-c99ref21-yuv/`、`build-spec21/`、`build-verify21/`，不纳入版本控制。

**关键证据（本报告写作时复跑/核对）**

- `python -B research/qoi-next/c99ref21_core/count_lines.py`：`qoi_unified.h` 503/205/22,677、`qoi_unified_core.h` 247/152/9,875；TOTAL **750 counted / 357 分号 / 32,552 B**，7 项硬检全 PASS；与 `results/logs/count_lines.txt` 一致。
- `python -B research/qoi-next/tools18/count_lines18.py research/qoi-next/c99ref21_yuv/qoi_yuv.h`：**1,382 counted / 916 分号 / 58,033 B**、max=121（>120=1，第 913 行）、>140=0、0 逗号、0 压行；硬检 4 PASS / 3 FAIL（counted>800、分号>800、bytes>44 KiB）；与 T2 报告一致。
- SHA-256（本报告写作时 `Get-FileHash` 复算）：`c99ref21_core/qoi_unified.h` `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f`；`qoi_unified_core.h` `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c`；`c99ref21_yuv/qoi_yuv.h` `7b226b677cf36720010e69f5dabf3383b211a169de6bdccda7b560b15458b426`；`QP-spec.pdf` `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf`；`QP-spec.md` `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5`；`QNC3-spec.pdf` `4bac0931c5eb2581fd8a62f673e69df89e14d64371256de028eee62dbae4e3ce`；`QNC3-spec.md` `229a2e67cef8c2d61ae0c35649a9569fbf87a014a249804bbb651e0273f1a52a`；与各子报告、verify 一致。
- 子报告/verify 记录的关键事实（本报告未重跑）：`byte_equal.json` 256 项 diffs=0、504,117,674 B；`verify_420.json`/`verify_420_items.csv` 506 项 diffs=0、713,096,861 B、I420 350/350 胜 QOY3；`real_o2_422.txt` `SUMMARY items=898 failures=0 stream_bytes=1258944777`；`tests_o2.log`/`tests_san.log` 28,351/0；`tests_o2.txt`/`tests_san.txt` 5,950/0；QP/QNC3 `crosscheck_results.json` `ok=true`、`errors=[]`；两份 `validation.json` `passed=true`。

**复现（WSL，工作树根目录）**

```sh
# T1 4:4:4 主核（严格 C99/O2 + ASan/UBSan + aarch64 交叉/QEMU + 插件/driver/yuvbench + 行数/SHA）
bash research/qoi-next/c99ref21_core/build.sh
python3 -B research/qoi-next/c99ref21_core/bench.py verify   # 6 manifest × 3 插件回环 + qoi_plus19 交叉解码
python3 -B research/qoi-next/c99ref21_core/bench.py bytes    # 256 项 qpu21 vs exp19 逐字节 + 双向解码
python3 -B research/qoi-next/c99ref21_core/bench.py time     # CPU11 3×80 ms 短筛（非最终）
python3 -B research/qoi-next/c99ref21_core/bench.py yuv      # I444/YUVA444P 计时 + 真实 74 项回环/压缩
python3 -B research/qoi-next/c99ref21_core/count_lines.py    # 2 头文件组合审计
# T2 420/422 扩展核
bash research/qoi-next/c99ref21_yuv/build.sh                 # 严格编译 + 测试 O2 + 插件/工具（不派生 11 GB）
python3 -B research/qoi-next/c99ref21_yuv/derive_422.py      # 确定性派生 4 布局（约 5.6 min，写 ignored）
python3 -B research/qoi-next/c99ref21_yuv/verify_420.py      # 420 全量逐字节/交叉/字节汇总（506 项）
bash research/qoi-next/c99ref21_yuv/check.sh                 # 422 全量回环、ASan、QEMU、simd17、单调、计时
python3 -B research/qoi-next/c99ref21_yuv/bench.py i420_strat 3 80 20
python3 -B research/qoi-next/c99ref21_yuv/bench.py yuva_strat 3 80 20
python3 -B research/qoi-next/c99ref21_yuv/bench.py 422 3 80 20
# 双规范交叉（C harness 由 spec21 构建在 ignored build-spec21/）
gcc -std=c99 -O2 -Iresearch/qoi-next/c99ref21_core bin/qoi-next-research/build-spec21/qp_harness.c -o bin/qoi-next-research/build-spec21/qp_harness
python3 -B research/qoi-next/qp-spec21/crosscheck_qp.py
gcc -std=c99 -O2 -Iresearch/qoi-next/c99ref21_yuv bin/qoi-next-research/build-spec21/qnc3_harness.c -o bin/qoi-next-research/build-spec21/qnc3_harness
python3 -B research/qoi-next/qnc3-spec21/crosscheck_qnc3.py
```

## 9. Git 状态

- 第 21 轮**尚未提交**；本报告写作时 HEAD 为 `c952ee1` `docs: record twentieth-round commit reference`。工作树 `feat-qoi-next` 当前为：本报告 `docs/qoi-next-validation-21.md`（新增，未暂存）与 `research/qoi-next/README.md`（修改，未暂存）；未跟踪 `research/qoi-next/{round21,c99ref21_core,c99ref21_yuv,qp-spec21,qnc3-spec21,round21-verify}` 与 `research/qoi-next/c99ref21_core.sha256.txt`。按约定**未执行 `git add`/`commit`/`stage`**；未启动正式静默窗口。
- 提交将包含：本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round21,c99ref21_core,c99ref21_yuv,qp-spec21,qnc3-spec21,round21-verify}` 目录与 `research/qoi-next/c99ref21_core.sha256.txt`。
- **§Commit**：`2d710a3` `docs: add twenty-first-round E+ core, shared 420/422 sampling trait and dual specs`（142 files changed, 24,035 insertions(+), 2 deletions(-)）；提交内容为本报告、`research/qoi-next/README.md` 更新、`research/qoi-next/{round21,c99ref21_core,c99ref21_yuv,qp-spec21,qnc3-spec21,round21-verify}` 与 `research/qoi-next/c99ref21_core.sha256.txt`。另有补提交记录本 hash。
