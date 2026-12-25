# QOI Next 第五轮：严格单遍字典优化与 {2,4,5} 集成（dict-tiers）报告

对应共享任务 `task-25`；工作目录 Windows `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`；
写入范围仅 `research/qoi-next/dict-tiers/` 与 `bin/qoi-next-research/build-dict-tiers/`；
未修改其他目录；未执行 `git add`/`git commit`/`git stage`。时间线 2026-12-26（UTC 2026-12-25 17:0x–17:14）。

承接 [docs/qoi-next-validation-4.md](../../../docs/qoi-next-validation-4.md)、[dict-opt/REPORT.md](../dict-opt/REPORT.md)、
[single-pass/REPORT.md](../single-pass/REPORT.md)、[lean-hot/REPORT.md](../lean-hot/REPORT.md)、[tiers-fast/REPORT.md](../tiers-fast/REPORT.md)。
本轮把 dict-opt 的严格单遍字典优化与 `{2,4,5}` 位宽集成到**同一实现**，并完成 scalar/SWAR/SIMD 交叉、字典碰撞/FIFO 回绕/stale 索引、错误/截断/容量、与已有各参考实现互操作/码流 parity、CPU4 25 样本×3 轮基准及两种负载条件下的对照。

## 0. 结论摘要

- **集成完成且正确性通过**：`dict_tiers_test` **29,632 checks / 0 failures**（exit 0；日志 `results/dict_tiers_test.log`）。同一实现支持字典 none、direct-FNV（基线对照）、QND-H1 direct-fast、FIFO（编码 h128/h256 1-way 或 h256x2 2-way MRU 哈希桶槽号提示+16 B 内容校验；解码严格按 FIFO 写指针）；标签 RUN `0x00` / DIFF2 `0x01` / DIFF4 `0x02` / RAW `0x03` / DIFF5 `0x07` / INDEX `0x40–0x7F`；固定 4:2:0、无 alpha、单 Slice、LEFT、16 样本块、32 B 头。
- **`{2,4,5}` 码流/语义严格单遍**：解码器逐 tag 单次前进、每个输出字节只写一次、每个 durable 块（DIFF2/DIFF4/DIFF5/RAW）写字典恰好一次；RUN/INDEX 不写；没有 DICT_SPEC、乐观省略、回退重跑或回读。编码器 `total_tags` 按几何在写头时一次写入、此后只追加、头不回填（encoder trace spans 从 `dst+32` 起严格连续，末地址=`dst+out_size`）。
- **与既有实现的互操作/parity 全部通过**：`{2,4}` 策略的码流与未改动的 dict-opt 参考编码器逐字节相同（91 个 op 对应的流字节与编码器 stats 全部相等），与 prototype `qn_encode` 在 none/FNV/FIFO-linear 下逐字节相同；prototype `qn_decode`、qnsp strict、dict-opt 参考解码器均能解 `{2,4}` 流。`{2,4,5}` 的 DIFF5 载荷（dict=none）与 lean-hot `{2,4,5}` 在全部 90 个小尺寸帧 + 7 个生成/真实帧 + 专门夹具上**逐字节相同**；`{2,4,5}` 的 none/FNV/FIFO 流可被 tiers-fast 解码器用 scalar/SWAR/SIMD 三路解码；prototype/qnsp/dict-opt 拒绝 bit10 流，tiers-fast 拒绝 direct-fast，策略/模式错配均返回 `DEC_ERR_FORMAT`。
- **码率收益（`{2,4,5}` 相对 `{2,4}`）**：photo 934,312→908,650 B（−25,662 B，−2.75%，6.9324 bpp）；真实 win_img28 6,288,156→6,057,162 B（none，−3.67%）/ 6,215,944→5,984,950 B（FIFO h256x2，−3.72%，5.1953 bpp）；win_img0 none −2.95%、FIFO h256x2 −3.01%（3.7854 bpp）；ui none −4.08%（2.2191 bpp）、ui direct-fast −0.91%、**ui FIFO h256x2 仅 −0.06%（98868→98808 B，−60 B，DIFF5 只出现 10 块）**；noise 不变（12.7502 bpp）。
- **字典选择（回答核心问题）**：
  - **UI：`{2,4,5}` + FIFO h256x2 明显优于 none/direct**。bpp 0.7538（none 2.2191、direct-fast 0.9392、FNV 0.9538）；INDEX 15,055、命中率 99.74%（none 无字典、direct-fast 86.48%）；解码 instr/B 1.22（none 1.39、direct-fast 1.29、FNV 1.33），低争用集解码 5881 MP/s（none 4875、direct-fast 6111、FNV 5176；P95 273 µs 为各流最低）；编码 4852 MP/s（direct-fast 4766、FNV 3744、linear 2540，即 linear 的 1.91×），instr/B 1.44（direct-fast 1.51、FNV 1.77）。纯编码速度 h256 更快（5405 MP/s）但 bpp 0.8050（比 h256x2 多 6.8% 字节）。
  - **真实 4K：FIFO h256x2 优于 direct（码率略低 + 解码快 1.06–1.15×），但不优于 none 的整体速度**。win_img28/nv12：h256x2 5.1953 bpp vs none 5.2580（−1.19%）、direct-fast 5.2007（−0.10%）；解码 1397.8 MP/s = none 的 0.873×、direct-fast 的 1.121×、FNV 的 1.748×；编码 744.4 = direct-fast 的 0.815×、FNV 的 1.370×、线性 FIFO 的 4.375×、none 的 0.533×。win_img0/nv12：h256x2 3.7854 bpp vs none 3.8684（−2.15%）、direct-fast 3.7882（−0.07%）；解码 1297.7 = none 0.731×、direct-fast 1.058×、FNV 1.715×；编码 794.7 = direct-fast 0.839×、FNV 1.503×、linear 4.325×。**速度优先的真实 4K 仍应关闭字典（none）；需要省字节时用 FIFO h256x2（或编码优先时 h256/h128），不建议 direct。**
  - **photo/noise：应使用 none**。所有字典模式 INDEX=0、码流字节与 none 完全相同（photo 908,650 B、noise 1,671,200 B）；none 解码/编码均最快（photo dec 2485 vs h256x2 1983、direct-fast 1645；enc 1986 vs 903/1103；noise dec 3740 vs 3330/2130；enc 2680 vs 1203/1374）。
  - **FIFO 编码优化后仍可接受**：h128/h256 编码约为 direct-fast 的 0.88–1.13×；h256x2 约 0.81–1.02×（photo 0.81–0.82、真实 0.82–0.90、UI 1.02）；相对 FNV direct 为 1.19–2.14×（其中 h256x2 1.30–1.85×）、线性 64 槽 FIFO 的 1.9–7.1×（UI 1.91×、photo 5.6×、真实 4.3–4.9×）。不再出现“线性 FIFO 慢一个量级”的问题；若编码优先用 h128/h256（与 direct-fast 基本持平），若码率优先用 h256x2。
  - **direct-fast 与 FNV 对照**：direct-fast 解码为 FNV 的 1.18–2.21×（photo 约 2.0–2.2×、真实 1.56–1.69×、win0 1.62×、UI 1.18×：photo 1645 vs 801、真实 1246 vs 800、win0 1226 vs 757、UI 6111 vs 5176），编码为 1.27–2.24×（photo 约 1.9–2.2×、真实 1.67–1.79×、UI 1.27×），码率几乎相同或 UI 略低（0.9392 vs 0.9538）；FNV 不再有性能优势。FIFO h256x2 在码率与解码上均优于 direct-fast（UI 差距大；真实解码快 1.06–1.15×、字节略低），direct-fast 只保留“必须无环直接映射”的定位。
- **`{2,4,5}` 的代价与适用**：相对 `{2,4}`，解码 instr/B 在 photo/UI/win28/win0 增加 5–24%，编码 instr/B 增加 5–31%（photo/UI none ~23–31%）；MP/s 相应下降。**UI + FIFO h256x2 时 DIFF5 只命中 10 块、仅省 60 B，却增加 dec 9.0% / enc 4.7% instr——该组合下 `{2,4}` 更划算**；而 UI none/direct 与 photo/真实图开字典时，`{2,4,5}` 带来 0.9–4.1% 字节收益，可按码率需求选用。
- **测量环境限制（重要）**：两套三轮均在共享负载下采集。第一组正式轮 loadavg 5.11→5.91（并发编译/基准多），低争用复测 loadavg 4.02→4.63（CPU4 基本独占，但 1 分钟 loadavg 仍 ~4，其他 workflow 的编译与 geometry 基准仍在其他核运行）。同程序 `{2,4}` 与 dict-opt 的 instr/B 逐 op 比 **1.000**、码流全等，但 quiet 集 MP/s 比中位仅 0.864（0.747–1.026），说明当前宿主单核频率/共享资源使绝对 MP/s 偏低且抖动大；**结论以 instr/B、码率与同程序同轮比值为主，绝对 MP/s 只作参考，不可与 dict-opt 安静轮（loadavg 0.97–0.99）直接等同比较。**

## 1. 实现与码流

### 1.1 固定子集与文件

- 仅 4:2:0（NV12 / I420），无 alpha，单 Slice，LEFT 预测，16 样本块，32 B 头；短尾按几何直接写原值、无标签、不查/不写字典；4:2:0 奇数末行无下行 Y。
- `qn_dt_decode.hpp`：从 dict-opt `qn_do_decode.hpp` 复制扩展（namespace `qndt`），固定 4:2:0；保留 `UNPACK_SCALAR` / `UNPACK_SWAR` / `UNPACK_SIMD` 三路，新增 `TierPolicy {2,4}/{2,4,5}` 与三路 DIFF5 解包；SIMD 全几何快路径为单次扫描（每块 `end−p<9` 边界转 scalar 全检查路径，DIFF5 另检查 10 B 载荷），generic 几何全标量边界检查。
- `qn_dt_encode.hpp`：从 dict-opt `qn_do_encode.hpp` 复制扩展（namespace `qndt`）；新增 `POLICY` 模板参数、DIFF5 发射（标量 bit pack + SSE2 路径）；其余扫描、字典查找、append-only 结构不变。
- `qn_dt_hash.hpp`：QND-H1 哈希原样沿用（显式小端 uint64，2 并行乘 + rotl31 + xor + 结尾乘），编码器/解码器共享。
- `dict_tiers_test.cpp` / `dict_tiers_bench.cpp` / `build.sh` / `run_all.sh` / `quiet_retest.sh` / `make_tables.py`；结果目录 [results/](results/)。

### 1.2 头 flags（实验性，精确匹配）

沿用 32 B 头：magic `QNXT`、version 1、model=1、sampling=2、alpha=0、width/height、offset 24 的 `total_tags`（= 几何隐含的完整块数，短尾不计），reserved 全 0。flags 布局：

| 策略 | none | direct-FNV | FIFO | direct-fast（QND-H1） |
|---|---:|---:|---:|---:|
| `{2,4}`（dict-opt 基线） | 4 | 5 | 6 | 0x805（2053） |
| `{2,4,5}` | 1028（0x404） | 1029（0x405） | 1030（0x406） | 0xC05（3077） |

- bit 0–1 = 字典（none=0/FNV direct=1/FIFO=2/direct-fast=3）；bit 2 = DIFF2 启用；bit 10（`0x400`）= `{2,4,5}` 档位扩展（与 tiers-fast 的约定一致）；bit 11（`0x800`）= direct-fast 实验位（沿用 dict-opt）。
- flags 必须精确等于目标（字典×策略）值：`{2,4}` 与 `{2,4,5}` 互不兼容；prototype 的 mask `0x3FF` 使含 bit10/bit11 的流被拒绝；qnsp 与未改的 dict-opt 解码器只接受 4/5/6/0x805。
- 因此 prototype/qnsp/dict-opt 可直接解码本实现 `{2,4}` 流（none/FNV/FIFO；direct-fast 仍仅 dict-opt 参考与本实现支持）；tiers-fast 解码器（要求 bit10、接受完整档位）可解码本实现 `{2,4,5}` 的 none/FNV/FIFO 流。

### 1.3 标签与 DIFF5

| 标签 | 名称 | 载荷 | 残差范围 / 语义 |
|---|---|---:|---|
| `0x00` | RUN | 0 B | 16 样本均等于当前左值；不写字典 |
| `0x01` | DIFF2 | 4 B | 2-bit 二补码，∈[−2,1]；与 prototype 相同；写字典 |
| `0x02` | DIFF4 | 8 B | 4-bit 二补码，∈[−8,7]；与 prototype 相同；写字典 |
| `0x07` | **DIFF5** | **10 B** | 5-bit 二补码，∈[−16,15]；新增；写字典 |
| `0x03` | RAW | 16 B | 原值；写字典 |
| `0x40–0x7F` | INDEX | 0 B | 低 6 位槽号；槽必须已写；不写字典 |

- DIFF5 位布局：16 个残差按样本 i 放在位偏移 `i*5`，小端 LSB-first，载荷 `ceil(16*5/8)=10 B`；与 tiers-fast / lean-hot `TAG_DIFF5=0x07` 完全一致。符号扩展：5 bit 原始值 0..15 → 0..15，16..31 → −16..−1。
- 编码决策顺序（完整块）：RUN → INDEX（仅 direct/FIFO 查字典）→ DIFF2 → DIFF4 → DIFF5（仅 `{2,4,5}`）→ RAW。`{2,4}` 不产生 `0x07`（流中出现即 `DEC_ERR_CORRUPT`）。`{2,4,5}` 不产生 `0x06`(DIFF3)/`0x08`(DIFF6)（`DEC_ERR_CORRUPT`）。
- 残差语义与 prototype 相同：`r_i = int8(vals[i] − prev)`，prev 为左值或前一重构样本（模 256）。

### 1.4 字典模式与 FIFO 编码索引

- **none**：不查不写，INDEX 不会出现。
- **direct-FNV（基线对照）**：prototype 同款 FNV-1a(16 B) 折叠 6 bit；槽有效且 16 B 相等才 INDEX，否则写槽（碰撞覆盖）。
- **direct-fast（QND-H1）**：槽号 = QND-H1 `h & 63`；编码器/解码器共享 `dt_hash_block64/dt_hash_words`；SIMD 解码从结果寄存器取两 64 位字喂同一哈希。
- **FIFO**：64 槽环形字典，解码器**严格按写指针**：每遇到完整非 RUN/非 INDEX 块（DIFF2/DIFF4/DIFF5/RAW）才写 `dict[wptr]` 并 `wptr=(wptr+1)&63`；INDEX 只读槽、不推进写指针；RUN/短尾不写。编码器只在完整块非 RUN、未命中时写 `wptr`，命中只发 INDEX——与解码器写顺序一致，故 INDEX 槽内容始终等于该块。
- FIFO 编码查找（仅编码器，不入码流）：`FIFO_LINEAR`（参考，扫 0..63）、`FIFO_HASH128/HASH256`（1-way 桶= `h&127/255` → 槽号）、`FIFO_HASH256_2WAY`（256 桶×2 槽 MRU，依次校验两个候选）。桶条目只存槽号（0xFF=空）；每次候选命中都必须 `valid[s] && memcmp(dict[s], vals, 16)==0` 才成立，否则普通未命中（写 DIFF/RAW 并在 wptr 写槽），**绝不发错误 INDEX**。

### 1.5 严格单遍与 append-only

- 解码：`decode_420_fast_simd<NV12, D, P>` 只调用一次；每个 tag 只由 `decode_block_simd` 读取一次，`QNDT_TRACE_TAG` 记录严格递增的 tag 地址；每个输出区间只交付一次；每个可写块恰调用一次 `dict_write_vec`/`dict_write`（包括无 INDEX 的流与 DIFF5 块）；没有省略/重置/第二次扫描/输出回读。
- 编码：每块只前向处理输入一次；`total_tags` 在写头时按 `full_blocks_420` 预写，之后只追加 payload；无帧头回填。`QNDT_ENC_TRACE_SPAN` 记录每块 span。
- 本轮只实现整帧调用接口的严格单遍；未设计分块流式输入/增量输出 API。

## 2. 正确性验证

`dict_tiers_test`（默认 `-O2` SSE2；CPU4）：**29,632 checks, 0 failures**，exit 0。日志：`results/dict_tiers_test.log`（17:14:10–17:14:29 UTC 重跑，loadavg 3.23→3.17）。测试累计计数：hash 3,004 → DIFF5 内核 3,009 → 尺寸矩阵 26,611 → 最终 29,632。

### 2.1 覆盖与计数

| 类别 | 内容 | 结果 |
|---|---|---|
| 哈希向量 | 4 固定向量 + 1,000 随机块 byte-loader/word/slot/bucket 一致 | 通过（累计 3,004） |
| DIFF5 内核 | lut10 1024 项；全 0/全 1 特殊载荷；5,000 随机 10 B 载荷下 scalar==SWAR==SIMD 输出与末左值；独立 bit 读取器核对位布局 | 通过（累计 3,009） |
| DIFF5 边界夹具 | 32×2 NV12 六块：`+15/−16`→DIFF5、`+16`→RAW、`−8,+7`→DIFF4、`−17`→RAW、`−2,+1`→DIFF2、全 0→RUN；`{2,4}` 得到 `03,03,02,03,01,00`，`{2,4,5}` 得到 `07,03,02,03,01,00`；DIFF5 载荷与独立 bit packer/lean-hot 相同；cut=32/33..42/43 错误码 | 通过 |
| 尺寸矩阵 | 15 尺寸（1×1…280×175，含奇宽/奇高/短尾）× NV12/I420 × 3 图案 × 2 策略 ×（4 模式 + FIFO 4 查找）= 1,260 配置；标量编码器字节==SIMD 编码器；3 解包解码；哨兵/容量/头字段 | 26,611 累计 checks / 0 fail |
| 生成/真实大帧 | photo nv12/i420、ui/nv12、noise/nv12（1024²）、win_img28 nv12/i420、win_img0/nv12（3840×2400）全策略/模式/查找 | 全部通过 |
| 互操作/parity | 见 §2.2 | 全部通过 |
| direct 碰撞 | 对 QND-H1 与 FNV 各构造 6-bit 槽碰撞 A/B；两种策略×两 direct 模式：前 3 块非 INDEX、第 4 块 INDEX 到碰撞槽、roundtrip、`slot_conflict>=2` | 通过 |
| FIFO 回绕/stale | 72 块：block70=已被覆盖的 block5，block71=block70；两策略×4 查找：tags70/71=`03/46`、INDEX=1；h128/h256/h256x2 stale=19/11/12；3 解包 roundtrip；`{2,4,5}` 另用 tiers-fast 解码 | 通过 |
| 错误/容量 | 每策略×4 模式：编码 cap−1→CAPACITY；解码 cap−1→CAPACITY、null dst→ARGUMENT、未知 policy→UNSUPPORTED、未知 dict/fifo→UNSUPPORTED；26 种头/tag 变异；`{2,4}` 中 `0x07` 禁用标签→CORRUPT；`{2,4,5}` 中 `0x06/0x08`→CORRUPT | 通过 |
| 截断 | 8 条 64×64 流（2 策略×4 模式）全部严格前缀 33,346 条全部拒绝，3 解包错误码一致（`parity_bad=0`，全部 TRUNCATED）；DIFF5 首块 cut=32/33–42/43 逐点核对 TRUNCATED | 通过 |
| 单字节异或 fuzz | direct-fast 与 fifo-h256x2，每 3 字节采样：5,176 次变异，4,580 次仍为合法替代流；SIMD vs scalar 状态/输出一致 0 失配；`{2,4}` 与 dict-opt 参考解码器状态/输出一致 0 失配；未写越 `dst need` | 通过 |
| 单遍 trace | 4 帧（photo nv12/i420、win_img28 nv12/i420）×2 策略×4 模式：tag 事件=满块、地址严格递增、输出区间不重叠、交付字节=输出大小、dict 写=durable 块（含 DIFF5）且 RUN/INDEX 不写；encoder spans 连续/头不回填/哨兵保持 | 通过 |

### 2.2 互操作与码流 parity（逐帧/逐字节）

| 流 | prototype `qn_encode` | prototype `qn_decode` | qnsp strict | dict-opt 参考编码器 | dict-opt 参考解码器 | tiers-fast 解码器 | lean-hot payload |
|---|---|---|---|---|---|---|---|
| `{2,4}` none | 逐字节相同 | 解出原帧 | 解出原帧 | 逐字节相同 | 解出原帧 | —（未单测；flags 缺 bit10） | payload 相同（dict=none 专用比对） |
| `{2,4}` direct-FNV | 逐字节相同 | 解出原帧 | 解出原帧 | 逐字节相同 | 解出原帧 | —（未单测；flags 缺 bit10） | —（仅 none 比对） |
| `{2,4}` FIFO（4 查找；prototype 仅线性） | 线性逐字节相同 | 线性解出原帧 | 全部解出原帧 | 全部逐字节相同 | 全部解出原帧 | —（未单测；flags 缺 bit10） | —（仅 none 比对） |
| `{2,4}` direct-fast | 拒绝（bit11） | — | 拒绝（FORMAT） | 逐字节相同 | 解出原帧 | —（未单测；flags 不匹配） | —（仅 none 比对） |
| `{2,4,5}` none/FNV/FIFO | 拒绝（bit10） | — | 拒绝（FORMAT） | 拒绝（FORMAT） | 拒绝（FORMAT） | **三解包解出原帧** | **逐字节相同 payload**（dict=none 专用比对） |
| `{2,4,5}` direct-fast | 拒绝（qn_decode_info） | — | —（未单测；flags 不匹配） | —（未单测；flags 不匹配） | —（未单测；flags 不匹配） | 拒绝（flags 0xC05） | —（仅 none 比对） |

- `{2,4}`：90 个矩阵帧 + 7 个大帧，全部与 dict-opt 参考编码器字节相同；prototype 对 none/FNV/FIFO-linear 逐字节相同且 `qn_decode` 解出原帧；`qn_decode_info` 拒绝 direct-fast 与全部 `{2,4,5}`。
- `{2,4,5}` DIFF5 载荷与 lean-hot 在全部 90 矩阵帧 + 7 大帧（dict=none）上 payload 逐字节相同（头 flags 不同属预期）；`tiers-fast` 解码器对 none/FNV/FIFO 的 3 种解包均解出原帧（矩阵 + 大帧）。
- 策略错配双向 `DEC_ERR_FORMAT`；direct-fast ↔ FNV 错配 `DEC_ERR_FORMAT`。

## 3. 基准方法

### 3.1 环境与测量

- 环境：WSL2 x86-64，Intel Core i9-9900K（8 物理核/16 逻辑 CPU；CPU4 的 SMT 兄弟为 CPU12），Linux 6.18.58.1-microsoft-standard-WSL2，GCC 16.2.1；主构建 `g++ -O2 -std=c++14 -DNDEBUG -Wall -Wextra -Wno-unused-parameter`（SSE2 基线，无 `-march/-mssse3/-mavx2`）。TSC 标定 3.600 GHz。
- 绑核：`taskset -c 4` + 程序内 `sched_setaffinity` 到 **CPU4**。
- 程序：`dict_tiers_bench`，**同一可执行文件、同一编译参数**，每个场景同时测 2 个策略 × 7 条流 × 编/解码 = **28 个算子**：`dec-{2_4_5,2_4}-{none,direct-fnv,direct-fast,fifo-linear,fifo-h128,fifo-h256,fifo-h256x2}` 与对应 `enc-*`。每个场景先预编码并解码校验（解码==原始帧；编码==预编码字节流）；每个计时样本后再次校验，失败即退出。`{2,4}` 流另用 qnsp strict 解码器预校验。
- 采样：每轮 warmup 3 + 25 样本；样本内算子顺序按 `(sample_index + op_index) % 28` 轮转；时间 `CLOCK_MONOTONIC_RAW`；`perf_event_open` 每线程采 cycles/instructions/branches/branch-misses（exclude_kernel=1、exclude_hv=1）；两套三轮均 `perf_available=true`、`perf_multiplexed=false`。
- 聚合：每轮取 25 样本中位数；聚合 MP/s = 三轮逐轮中位数的中位数；聚合 P95 = 三轮逐轮 P95（线性插值）的中位数。`instr/B`、`br-miss/B`、`cycles/B` 均按**原始输入字节**归一（1024² 4:2:0 = 1,572,864 B；4K = 13,824,000 B）。bpp = 8×码流字节/像素，含 32 B 头。
- 每场景/每轮 loadavg 与完整逐样本 ns/tsc/硬件计数记录在 JSON、日志与 [results/ENV.txt](results/ENV.txt) / [results/ENV_quiet.txt](results/ENV_quiet.txt)。

### 3.2 两套三轮与负载条件

| 集 | 文件 | 轮次 UTC | 每轮 loadavg 开始→结束（1 分钟值） | 负载情况 |
|---|---|---|---|---|
| **A：主运行**（`run_all.sh 3` 写 `round*.json`） | `dict_tiers_bench_round{1,2,3}.json` | 17:07:47 / 17:08:34 / 17:09:18（各约 45 s） | 5.11→5.28 / 5.28→5.94 / 5.94→5.91 | 其它 workflow 编译、geometry 基准、isa 测试并发；CPU4 上偶有其它编译迁入（SMT 兄弟 CPU12 也被占） |
| **B：低争用复测**（主表采用；`quiet_retest.sh 3` 写 `quiet*.json`） | `dict_tiers_bench_quiet{1,2,3}.json` | 17:10:53 / 17:11:31 / 17:12:11（各约 38 s） | 4.02→3.82 / 3.82→4.14 / 4.14→4.63 | CPU4 上基本只有本基准进程；geometry_test 在 CPU2、偶发 cc1plus 在其他核；**loadavg 仍为 3.8–4.6，并非 dict-opt 安静轮的 0.97–0.99** |

- 对照：dict-opt 已有三轮（`research/qoi-next/dict-opt/results/dict_opt_bench_round{1,2,3}.json`，CPU4，25×3，loadavg **0.97–0.99**）作为 `{2,4}` 基线。
- **为什么主表用 B 集**：B 集 CPU4 竞争更少，MP/s 更接近 dict-opt 安静值（如 `{2,4}` photo/nv12 none 3080 vs dict-opt 3227）；A 集作为“并发负载下结论方向是否一致”的稳健性对照（见 §4.6）。两集均由同一二进制、同一程序产生。
- **噪声声明**：即使 B 集，MP/s 逐轮波动仍明显（例如 UI none 4875/4563/5110、win0 FIFO h256x2 1611/1182/1298、photo i420 none 2999/3287/3501）；`instr/B` 与 `br-miss/B` 跨轮稳定（如 photo none 2.98 每轮相同），是负载无关的可靠证据。下文结论同时引用码率、instr/B、P95 与同程序同轮比值，绝对 MP/s 只作量级参考。

## 4. 结果（主表 = B 集，低争用复测；A 集见 §4.6）

### 4.1 `{2,4,5}` 码流字节、bpp、标签与命中（B 集；各轮相同）

（完整表见 [results/streams_quiet.csv](results/streams_quiet.csv)。win_img28 的 nv12 与 i420 字节/标签/命中逐项相同，合并一行；photo 四种字典+四种查找与 none 字节完全相同，合并一行。`{2,4}` 对照见 §4.4/§4.5。）

| 场景 | 流 | bytes | bpp | D2 | D4 | D5 | RAW | RUN | INDEX | hit% | stale | 空桶 | slot 冲突 |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| gen/photo/nv12（i420 同） | none / 全部字典 | 908650 | 6.9324 | 264 | 91715 | 4277 | 2048 | 0 | 0 | 0.00 | 0 | 0 | 0 |
| gen/ui/nv12 | none | 290866 | 2.2191 | 576 | 3712 | 2061 | 8745 | 83210 | 0 | 0.00 | 0 | 0 | 0 |
| gen/ui/nv12 | direct-fnv | 125010 | 0.9538 | 1 | 391 | 215 | 1337 | 83210 | 13150 | 87.12 | 0 | 0 | 1916 |
| gen/ui/nv12 | direct-fast | 123102 | 0.9392 | 1 | 843 | 189 | 1008 | 83210 | 13053 | 86.48 | 0 | 0 | 2014 |
| gen/ui/nv12 | fifo-linear | 98808 | 0.7538 | 1 | 10 | 10 | 18 | 83210 | 15055 | 99.74 | 0 | 0 | 0 |
| gen/ui/nv12 | fifo-h128 | 107854 | 0.8229 | 9 | 205 | 181 | 377 | 83210 | 14322 | 94.89 | 741 | 31 | 0 |
| gen/ui/nv12 | fifo-h256 | 105510 | 0.8050 | 9 | 200 | 101 | 283 | 83210 | 14501 | 96.07 | 559 | 34 | 0 |
| gen/ui/nv12 | fifo-h256x2 | 98808 | 0.7538 | 1 | 10 | 10 | 18 | 83210 | 15055 | 99.74 | 5 | 34 | 0 |
| gen/noise/nv12 | none / 全部字典 | 1671200 | 12.7502 | 0 | 0 | 0 | 98304 | 0 | 0 | 0.00 | 0 | 0 | 0 |
| real/win_img28/nv12=i420 | none | 6057162 | 5.2580 | 261337 | 375779 | 38499 | 47285 | 141100 | 0 | 0.00 | 0 | 0 | 0 |
| real/win_img28/nv12=i420 | direct-fnv | 5991702 | 5.2011 | 247988 | 374521 | 38499 | 47160 | 141100 | 14732 | 2.04 | 0 | 0 | 708104 |
| real/win_img28/nv12=i420 | direct-fast | 5991202 | 5.2007 | 247939 | 374503 | 38499 | 47150 | 141100 | 14809 | 2.05 | 0 | 0 | 708027 |
| real/win_img28/nv12=i420 | fifo-linear | 5984646 | 5.1950 | 246352 | 374447 | 38499 | 47165 | 141100 | 16437 | 2.27 | 0 | 0 | 0 |
| real/win_img28/nv12=i420 | fifo-h128 | 5992426 | 5.2018 | 248077 | 374517 | 38499 | 47185 | 141100 | 14622 | 2.02 | 708150 | 128 | 0 |
| real/win_img28/nv12=i420 | fifo-h256 | 5988710 | 5.1985 | 247254 | 374484 | 38499 | 47175 | 141100 | 15488 | 2.14 | 707156 | 256 | 0 |
| real/win_img28/nv12=i420 | fifo-h256x2 | 5984950 | 5.1953 | 246418 | 374448 | 38499 | 47167 | 141100 | 16368 | 2.26 | 1412296 | 256 | 0 |
| real/win_img0/nv12 | none | 4456446 | 3.8684 | 531756 | 67517 | 22559 | 43729 | 198439 | 0 | 0.00 | 0 | 0 | 0 |
| real/win_img0/nv12 | direct-fnv | 4364254 | 3.7884 | 511784 | 66930 | 22539 | 43266 | 198439 | 21042 | 3.16 | 0 | 0 | 644455 |
| real/win_img0/nv12 | direct-fast | 4363954 | 3.7882 | 511764 | 66928 | 22541 | 43252 | 198439 | 21076 | 3.17 | 0 | 0 | 644421 |
| real/win_img0/nv12 | fifo-linear | 4360630 | 3.7853 | 511412 | 66917 | 22539 | 43139 | 198439 | 21554 | 3.24 | 0 | 0 | 0 |
| real/win_img0/nv12 | fifo-h128 | 4363426 | 3.7877 | 511723 | 66923 | 22539 | 43233 | 198439 | 21143 | 3.18 | 644290 | 128 | 0 |
| real/win_img0/nv12 | fifo-h256 | 4362106 | 3.7866 | 511581 | 66919 | 22539 | 43188 | 198439 | 21334 | 3.21 | 643971 | 256 | 0 |
| real/win_img0/nv12 | fifo-h256x2 | 4360726 | 3.7854 | 511420 | 66917 | 22539 | 43143 | 198439 | 21542 | 3.24 | 1287270 | 256 | 0 |

说明：`hit% = INDEX / lookups`（lookups = 非 RUN、非 INDEX 的满块数；none 不查找记 0）。photo/noise 所有字典 `INDEX=0`、`lookups=98304`，direct 槽冲突 98,240/98,304、FIFO hash stale≈全部查找（内容校验全部拒绝），字节与 none 完全相同。UI h256x2 与 linear 字节相同（98,808，99.74% 命中），h256/h128 有 3.68%/4.87% 命中损失（bpp 0.8050/0.8229）。真实 win28 h256x2 命中 2.26%（linear 2.27%，h128 2.02%），字节差 1.6 KB 内；win0 h256x2 3.24%（linear 3.24%）。

### 4.2 `{2,4,5}` 编解码 MP/s、P95、instr/B、br-miss/B（B 集三轮聚合；完整逐轮见 [SUMMARY_quiet.md](results/SUMMARY_quiet.md)）

| 场景 | 流 | bpp | dec MP/s | dec P95 µs | dec instr/B | enc MP/s | enc P95 µs | enc instr/B | enc br-miss/B |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| gen/photo/nv12 | none | 6.9324 | 2485.4 | 658.4 | 2.98 | 1985.6 | 1001.2 | 3.76 | 0.00374 |
| gen/photo/nv12 | direct-fnv | 6.9324 | 800.9 | 1954.9 | 7.77 | 575.1 | 2691.7 | 10.39 | 0.00367 |
| gen/photo/nv12 | direct-fast | 6.9324 | 1645.1 | 1009.1 | 4.49 | 1102.8 | 1539.4 | 6.47 | 0.00374 |
| gen/photo/nv12 | fifo-linear | 6.9324 | 2279.0 | 865.9 | 3.58 | 161.0 | 9961.3 | 56.45 | 0.00730 |
| gen/photo/nv12 | fifo-h128 | 6.9324 | 2313.7 | 783.7 | 3.58 | 1118.7 | 1573.2 | 6.99 | 0.00370 |
| gen/photo/nv12 | fifo-h256 | 6.9324 | 2276.0 | 783.0 | 3.58 | 969.6 | 1601.9 | 6.98 | 0.00378 |
| gen/photo/nv12 | fifo-h256x2 | 6.9324 | 1982.6 | 815.6 | 3.58 | 902.5 | 1815.9 | 8.07 | 0.00400 |
| gen/photo/i420 | none | 6.9324 | 2302.0 | 626.4 | 2.92 | 2456.3 | 733.4 | 3.41 | 0.00359 |
| gen/photo/i420 | direct-fnv | 6.9324 | 783.9 | 1910.4 | 7.70 | 556.6 | 2954.5 | 11.16 | 0.00378 |
| gen/photo/i420 | direct-fast | 6.9324 | 1734.6 | 993.3 | 4.42 | 1245.8 | 1350.8 | 6.42 | 0.00369 |
| gen/photo/i420 | fifo-linear | 6.9324 | 2406.6 | 735.4 | 3.48 | 156.8 | 9363.6 | 56.11 | 0.02047 |
| gen/photo/i420 | fifo-h128 | 6.9324 | 2439.7 | 734.7 | 3.48 | 1112.2 | 1549.4 | 7.11 | 0.00373 |
| gen/photo/i420 | fifo-h256 | 6.9324 | 2405.5 | 720.5 | 3.48 | 1131.9 | 1559.3 | 7.11 | 0.00376 |
| gen/photo/i420 | fifo-h256x2 | 6.9324 | 2387.5 | 699.8 | 3.48 | 1012.7 | 1749.1 | 8.23 | 0.00425 |
| gen/ui/nv12 | none | 2.2191 | 4874.8 | 327.0 | 1.39 | 4627.4 | 351.7 | 1.63 | 0.00051 |
| gen/ui/nv12 | direct-fnv | 0.9538 | 5175.6 | 356.8 | 1.33 | 3743.6 | 427.4 | 1.77 | 0.00061 |
| gen/ui/nv12 | direct-fast | 0.9392 | 6110.6 | 297.3 | 1.29 | 4766.3 | 389.0 | 1.51 | 0.00070 |
| gen/ui/nv12 | fifo-linear | 0.7538 | 6800.1 | 278.9 | 1.22 | 2540.2 | 629.9 | 3.24 | 0.00094 |
| gen/ui/nv12 | fifo-h128 | 0.8229 | 6826.7 | 285.0 | 1.24 | 4437.5 | 339.1 | 1.47 | 0.00078 |
| gen/ui/nv12 | fifo-h256 | 0.8050 | 5988.4 | 285.9 | 1.23 | 5405.0 | 316.3 | 1.45 | 0.00075 |
| gen/ui/nv12 | fifo-h256x2 | 0.7538 | 5881.0 | 273.4 | 1.22 | 4852.3 | 343.2 | 1.44 | 0.00065 |
| gen/noise/nv12 | none | 12.7502 | 3739.6 | 456.4 | 1.78 | 2680.4 | 686.8 | 3.15 | 0.00036 |
| gen/noise/nv12 | direct-fnv | 12.7502 | 1270.8 | 1262.6 | 5.46 | 651.1 | 2487.7 | 9.79 | 0.00042 |
| gen/noise/nv12 | direct-fast | 12.7502 | 2130.4 | 710.6 | 3.27 | 1373.6 | 1328.0 | 5.87 | 0.00042 |
| gen/noise/nv12 | fifo-linear | 12.7502 | 3312.0 | 510.6 | 2.34 | 168.4 | 7822.4 | 55.85 | 0.00084 |
| gen/noise/nv12 | fifo-h128 | 12.7502 | 3349.0 | 518.2 | 2.34 | 1298.5 | 1182.4 | 6.38 | 0.00046 |
| gen/noise/nv12 | fifo-h256 | 12.7502 | 3290.2 | 511.3 | 2.34 | 1394.0 | 1301.6 | 6.38 | 0.00053 |
| gen/noise/nv12 | fifo-h256x2 | 12.7502 | 3329.9 | 517.4 | 2.34 | 1202.8 | 1423.3 | 7.47 | 0.00068 |
| real/win_img28/nv12 | none | 5.2580 | 1602.0 | 7378.6 | 2.92 | 1396.7 | 8918.5 | 3.46 | 0.02409 |
| real/win_img28/nv12 | direct-fnv | 5.2011 | 799.7 | 15141.3 | 6.74 | 543.4 | 20899.2 | 9.29 | 0.02550 |
| real/win_img28/nv12 | direct-fast | 5.2007 | 1246.5 | 10249.9 | 4.13 | 913.3 | 13382.0 | 5.80 | 0.02545 |
| real/win_img28/nv12 | fifo-linear | 5.1950 | 1392.1 | 8555.7 | 3.38 | 170.1 | 63645.0 | 47.05 | 0.03122 |
| real/win_img28/nv12 | fifo-h128 | 5.2018 | 1438.0 | 8227.4 | 3.38 | 890.8 | 14644.5 | 6.24 | 0.02545 |
| real/win_img28/nv12 | fifo-h256 | 5.1985 | 1472.7 | 8327.4 | 3.38 | 905.0 | 13766.6 | 6.23 | 0.02554 |
| real/win_img28/nv12 | fifo-h256x2 | 5.1953 | 1397.8 | 8073.4 | 3.38 | 744.4 | 15319.4 | 7.13 | 0.02573 |
| real/win_img28/i420 | none | 5.2580 | 1600.8 | 7467.2 | 2.87 | 1562.6 | 7802.9 | 3.16 | 0.02424 |
| real/win_img28/i420 | direct-fnv | 5.2011 | 772.4 | 15102.4 | 6.67 | 578.9 | 19660.7 | 9.54 | 0.02559 |
| real/win_img28/i420 | direct-fast | 5.2007 | 1305.2 | 8782.8 | 4.06 | 969.2 | 12443.1 | 5.64 | 0.02601 |
| real/win_img28/i420 | fifo-linear | 5.1950 | 1553.6 | 7502.5 | 3.28 | 180.1 | 61607.7 | 46.75 | 0.04068 |
| real/win_img28/i420 | fifo-h128 | 5.2018 | 1560.6 | 7919.0 | 3.29 | 941.2 | 12643.7 | 6.21 | 0.02561 |
| real/win_img28/i420 | fifo-h256 | 5.1985 | 1445.3 | 8162.5 | 3.29 | 995.0 | 13143.0 | 6.20 | 0.02565 |
| real/win_img28/i420 | fifo-h256x2 | 5.1953 | 1500.0 | 8449.2 | 3.28 | 876.3 | 15047.2 | 7.12 | 0.02586 |
| real/win_img0/nv12 | none | 3.8684 | 1775.6 | 7050.9 | 3.02 | 1443.5 | 9377.6 | 3.11 | 0.02599 |
| real/win_img0/nv12 | direct-fnv | 3.7884 | 756.6 | 14832.5 | 6.44 | 528.6 | 20558.4 | 8.36 | 0.02839 |
| real/win_img0/nv12 | direct-fast | 3.7882 | 1226.2 | 9732.8 | 4.11 | 947.2 | 12575.6 | 5.23 | 0.02773 |
| real/win_img0/nv12 | fifo-linear | 3.7853 | 1493.6 | 8047.0 | 3.42 | 183.7 | 62293.2 | 43.03 | 0.03688 |
| real/win_img0/nv12 | fifo-h128 | 3.7877 | 1358.1 | 9030.7 | 3.42 | 949.2 | 13204.5 | 5.64 | 0.02769 |
| real/win_img0/nv12 | fifo-h256 | 3.7866 | 1395.0 | 8440.5 | 3.42 | 943.6 | 12998.5 | 5.64 | 0.02781 |
| real/win_img0/nv12 | fifo-h256x2 | 3.7854 | 1297.7 | 8671.3 | 3.42 | 794.7 | 14936.8 | 6.45 | 0.02821 |

分支失败（br-miss/B，B 集）：photo dec 0.0037–0.0042、enc 0.0036–0.0073（仅 linear 0.0073/0.0205）；UI dec 0.0004–0.0008、enc 0.0005–0.0009；noise dec 0.00034–0.00047、enc 0.00036–0.00084；真实 win28 dec 0.0214–0.0225、enc 0.0241–0.0312；win0 dec 0.0165–0.0183、enc 0.0260–0.0369（完整值在 key_compare_quiet.csv / streams_quiet.csv / SUMMARY_quiet.md）。4K 分支 miss 仍是合成图的 3–5 倍，是真实图解码的主要瓶颈之一；P95 在 4K 上为 7–15 ms 量级（FIFO h256x2 dec 8.1–8.7 ms，直方图见 JSON）。

### 4.3 `{2,4}` 同程序同轮对照（B 集聚合；供 §4.4 差值）

| 场景 | bpp none | bpp h256x2 | dec none | dec direct-fast | dec h256x2 | enc none | enc direct-fast | enc h256x2 | dec instr none/dfast/x2 | enc instr none/dfast/x2 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|---|
| gen/photo/nv12 | 7.1282 | 7.1282 | 3080.4 | 1708.9 | 2445.9 | 2439.1 | 1111.6 | 1076.8 | 2.43 / 3.94 / 3.02 | 3.04 / 5.74 / 7.32 |
| gen/photo/i420 | 7.1282 | 7.1282 | 3287.1 | 1899.6 | 2785.1 | 2578.9 | 1419.1 | 1148.5 | 2.36 / 3.88 / 2.94 | 2.72 / 5.72 / 7.50 |
| gen/ui/nv12 | 2.3135 | 0.7543 | 6657.6 | 5957.8 | 5692.6 | 6537.3 | 4929.8 | 6417.2 | 1.13 / 1.16 / 1.12 | 1.24 / 1.41 / 1.37 |
| gen/noise/nv12 | 12.7502 | 12.7502 | 3694.8 | 2270.6 | 2925.7 | 3076.8 | 1615.7 | 1302.4 | 1.84 / 3.33 / 2.40 | 2.60 / 5.30 / 6.88 |
| real/win_img28/nv12 | 5.4585 | 5.3958 | 1850.2 | 1373.5 | 1638.4 | 1680.8 | 1020.7 | 940.5 | 2.51 / 3.74 / 2.98 | 2.73 / 5.06 / 6.35 |
| real/win_img28/i420 | 5.4585 | 5.3958 | 2046.3 | 1388.1 | 1717.8 | 1710.3 | 1083.8 | 871.0 | 2.44 / 3.67 / 2.90 | 2.45 / 4.93 / 6.38 |
| real/win_img0/nv12 | 3.9859 | 3.9027 | 1898.0 | 1390.3 | 1665.3 | 1491.9 | 1067.2 | 926.4 | 2.80 / 3.91 / 3.23 | 2.66 / 4.77 / 5.95 |

### 4.4 `{2,4,5}` 相对 `{2,4}` 的码率收益与指令代价（B 集）

| 场景 | 流 | bytes `{2,4}`→`{2,4,5}` | Δbytes | bpp `{2,4}`→`{2,4,5}` | dec instr 变化 | enc instr 变化 |
|---|---|---:|---:|---|---:|---:|
| gen/photo/nv12 | none | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +22.6% | +23.5% |
| gen/photo/nv12 | direct-fast | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +14.1% | +12.8% |
| gen/photo/nv12 | fifo-h256x2 | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +18.4% | +10.3% |
| gen/photo/i420 | none | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +23.8% | +25.3% |
| gen/photo/i420 | direct-fast | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +14.0% | +12.2% |
| gen/photo/i420 | fifo-h256x2 | 934312→908650 | −25,662（−2.75%） | 7.1282→6.9324 | +18.4% | +9.8% |
| gen/ui/nv12 | none | 303232→290866 | −12,366（−4.08%） | 2.3135→2.2191 | +22.5% | +31.3% |
| gen/ui/nv12 | direct-fast | 124236→123102 | −1,134（−0.91%） | 0.9478→0.9392 | +11.1% | +6.8% |
| gen/ui/nv12 | fifo-h256x2 | 98868→98808 | −60（−0.06%） | 0.7543→0.7538 | +9.0% | +4.7% |
| gen/noise/nv12 | none | 1671200→1671200 | 0 | 12.7502→12.7502 | −3.4% | +21.3% |
| gen/noise/nv12 | direct-fast | 1671200→1671200 | 0 | 12.7502→12.7502 | −1.9% | +10.8% |
| gen/noise/nv12 | fifo-h256x2 | 1671200→1671200 | 0 | 12.7502→12.7502 | −2.6% | +8.6% |
| real/win_img28/nv12 | none | 6288156→6057162 | −230,994（−3.67%） | 5.4585→5.2580 | +16.3% | +26.5% |
| real/win_img28/nv12 | direct-fast | 6222196→5991202 | −230,994（−3.71%） | 5.4012→5.2007 | +10.6% | +14.6% |
| real/win_img28/nv12 | fifo-h256x2 | 6215944→5984950 | −230,994（−3.72%） | 5.3958→5.1953 | +13.2% | +12.2% |
| real/win_img28/i420 | none | 6288156→6057162 | −230,994（−3.67%） | 5.4585→5.2580 | +17.5% | +28.7% |
| real/win_img28/i420 | direct-fast | 6222196→5991202 | −230,994（−3.71%） | 5.4012→5.2007 | +10.4% | +14.4% |
| real/win_img28/i420 | fifo-h256x2 | 6215944→5984950 | −230,994（−3.72%） | 5.3958→5.1953 | +13.1% | +11.6% |
| real/win_img0/nv12 | none | 4591800→4456446 | −135,354（−2.95%） | 3.9859→3.8684 | +7.9% | +16.8% |
| real/win_img0/nv12 | direct-fast | 4499200→4363954 | −135,246（−3.01%） | 3.9056→3.7882 | +5.1% | +9.8% |
| real/win_img0/nv12 | fifo-h256x2 | 4495960→4360726 | −135,234（−3.01%） | 3.9027→3.7854 | +6.1% | +8.5% |

补充：UI fifo-h128 108940→107854（−1.00%）、fifo-h256 106116→105510（−0.57%）、linear 98868→98808（−0.06%）、direct-fnv 126300→125010（−1.02%）；win28/win0 的 h128/h256/linear/FNV 均同幅 −230,994 / −135,234~135,246 B。DIFF5 每替换一个 RAW 块省 6 B（17→11 B）；win28 的 38,499 个 DIFF5 = 230,994 B，win0 的 22,539 个 = 135,234 B，photo 4,277 个 = 25,662 B。

### 4.5 `{2,4,5}` 关键比值（B 集，同程序同轮）

| 场景 | bpp x2/none | bpp x2/direct-fast | dec x2/none | dec x2/direct-fast | enc x2/direct-fast | enc x2/FNV | enc x2/linear | enc h256/direct-fast | enc h128/direct-fast |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| gen/photo/nv12 | 1.000 | 1.000 | 0.798 | 1.205 | 0.818 | 1.57 | 5.61 | 0.88 | 1.01 |
| gen/photo/i420 | 1.000 | 1.000 | 1.037 | 1.376 | 0.813 | 1.82 | 6.46 | 0.91 | 0.89 |
| gen/ui/nv12 | 0.340 | 0.803 | 1.206 | 0.962 | 1.018 | 1.30 | 1.91 | 1.13 | 0.93 |
| gen/noise/nv12 | 1.000 | 1.000 | 0.890 | 1.563 | 0.876 | 1.85 | 7.14 | 1.02 | 0.95 |
| real/win_img28/nv12 | 0.988 | 0.999 | 0.873 | 1.121 | 0.815 | 1.37 | 4.38 | 0.99 | 0.98 |
| real/win_img28/i420 | 0.988 | 0.999 | 0.937 | 1.149 | 0.904 | 1.51 | 4.87 | 1.03 | 0.97 |
| real/win_img0/nv12 | 0.979 | 0.999 | 0.731 | 1.058 | 0.839 | 1.50 | 4.33 | 1.00 | 1.00 |

（x2 = fifo-h256x2；比值 >1 表示 x2 更快/字节更多。解码比值为 MP/s 比，受轮间噪声影响；instr/B 比值更稳定：例如 UI dec h256x2/none=1.22/1.39=0.878（x2 少 12% instr）、h256x2/direct-fast=1.22/1.29=0.946（x2 少 5% instr）；真实 win28 dec h256x2/none=3.38/2.92=1.158（x2 多 16% instr）、h256x2/direct-fast=3.38/4.13=0.818（x2 少 18% instr）。）

### 4.6 与 dict-opt 已有 `{2,4}` 结果对照

- 同程序 `{2,4}` 的 91 个 op 与 dict-opt 原始轮 JSON 对照：**码流字节与编码器 stats 全部相同（bytes_equal=True、stats_equal=True）**；**instr/B 比逐 op 全部 = 1.000（精确范围 1.000000022–1.000047350，最大相对差 4.7e-5；即集成实现未改变 `{2,4}` 指令数）**。
- quiet 集 MP/s 比（本程序 `{2,4}` / dict-opt）：中位 **0.864**，范围 0.747–1.026（91 op）。示例：photo/nv12 none dec 3080.4 vs 3227.4（0.954）；photo/i420 none 3287.1 vs 3449.3（0.953）；ui none 6657.6 vs 7042.1（0.945）；noise none 3694.8 vs 3602.1（1.026）；win_img28/nv12 none 1850.2 vs 2109.6（0.877）；win_img0/nv12 none 1898.0 vs 2307.6（0.823）；photo direct-fast dec 1708.9 vs 2104.7（0.812）；photo fifo-h256x2 dec 2445.9 vs 3126.3（0.782）；photo fifo-h256x2 enc 1076.8 vs 1205.8（0.893）。
- main 集（loadavg 5.1–5.9）同对照：MP/s 比中位 0.714，范围 0.47–0.869；instr/B 仍全 1.000。
- 结论：**实现正确性/指令数可逐 op 对齐 dict-opt；绝对 MP/s 差异主要来自共享负载/频率（dict-opt loadavg 0.97–0.99 vs 本任务 4.0–5.9），不应当作实现回退。** 完整逐 op 对照：[results/baseline_compare_quiet.csv](results/baseline_compare_quiet.csv)（B 集）、[results/baseline_compare.csv](results/baseline_compare.csv)（A 集）。

### 4.7 第一组（A 集，并发负载）对照

（完整数据：[results/SUMMARY.md](results/SUMMARY.md)、[results/summary.csv](results/summary.csv)、[results/key_compare.csv](results/key_compare.csv)；loadavg 5.11→5.91。）`{2,4,5}` 聚合 MP/s 示例：photo/nv12 none dec 1781.5 / enc 1439.6；h256x2 dec 1723.5 / enc 662.3；direct-fast dec 1165.5 / enc 798.9；UI none 3334.1 / 3374.9，h256x2 4519.7 / 3183.3，direct-fast 3795.1 / 2924.9；真实 win28/nv12 none 1413.1 / 1172.4，h256x2 1171.7 / 644.8，direct-fast 1069.3 / 824.6；win0 none 1681.4 / 1329.9，h256x2 1340.5 / 777.9。码率、标签、命中、instr/B 与 B 集逐项相同（instr/B 跨轮稳定）；MP/s 约比 B 集低 15–30%，方向性结论一致。

## 5. 讨论与建议

### 5.1 `{2,4,5}` + FIFO h256x2 是否在 UI/真实图优于 none/direct？

**UI（gen/ui/nv12）——是，FIFO h256x2 明确最优。**

- 码率：0.7538 bpp，none 2.2191（0.340×）、direct-fast 0.9392（0.803×）、FNV 0.9538（0.790×）、h128/h256 0.8229/0.8050；h256x2 与 linear 字节相同（98,808 B），命中率 99.74%，相对 linear 无命中损失。
- 解码：instr/B 1.22（各流最低），低于 none 1.39、direct-fast 1.29、FNV 1.33；B 集 MP/s 5881 vs none 4875（1.206×）、direct-fast 6111（0.962×）、FNV 5176（1.136×），P95 273 µs（各流最低）；A 集 4520 vs none 3334（1.356×）、direct-fast 3795（1.191×）。两集方向在“相对 none 明显更快、相对 direct-fast 同量级（instr 少 5%）”上一致；静默下 direct-fast 的 MP/s 偶有轮次略高（噪声），但 h256x2 字节少 19.7%、instr 少 5%、命中 99.74%，综合明显更优。
- 编码：4852 MP/s，direct-fast 4766（1.018×）、FNV 3744（1.296×）、linear 2540（1.910×）、none 4627；instr 1.44 低于 direct-fast 1.51、FNV 1.77；h256 编码更快（5405）但 bpp 0.8050（比 h256x2 多 6.8% 字节），h128 4438 且 bpp 0.8229（多 9.2%）。
- 因此 UI 推荐：**字典开启 → FIFO h256x2；若 `{2,4,5}` 与 `{2,4}` 可帧级选择，UI+FIFO h256x2 用 `{2,4}`（DIFF5 仅 10 块、省 60 B，却 +9.0% dec instr / +4.7% enc instr）**；UI none 时 DIFF5 仍有 2,061 块、−4.08% 字节，若必须用 none 则 `{2,4,5}` 有意义。

**真实 4K——相对 direct 是优的；相对 none，只赢码率（1.2–2.2%），速度不如 none。**

| 场景 | 流 | bpp | 相对 none bpp | dec MP/s | dec instr/B | enc MP/s | enc instr/B |
|---|---|---:|---:|---:|---:|---:|---:|
| win_img28/nv12 | none | 5.2580 | — | 1602.0 | 2.92 | 1396.7 | 3.46 |
| win_img28/nv12 | direct-fast | 5.2007 | −1.09% | 1246.5 | 4.13 | 913.3 | 5.80 |
| win_img28/nv12 | fifo-h256x2 | **5.1953** | **−1.19%** | 1397.8 | 3.38 | 744.4 | 7.13 |
| win_img28/i420 | none | 5.2580 | — | 1600.8 | 2.87 | 1562.6 | 3.16 |
| win_img28/i420 | direct-fast | 5.2007 | −1.09% | 1305.2 | 4.06 | 969.2 | 5.64 |
| win_img28/i420 | fifo-h256x2 | **5.1953** | **−1.19%** | 1500.0 | 3.28 | 876.3 | 7.12 |
| win_img0/nv12 | none | 3.8684 | — | 1775.6 | 3.02 | 1443.5 | 3.11 |
| win_img0/nv12 | direct-fast | 3.7882 | −2.07% | 1226.2 | 4.11 | 947.2 | 5.23 |
| win_img0/nv12 | fifo-h256x2 | **3.7854** | **−2.15%** | 1297.7 | 3.42 | 794.7 | 6.45 |

- 字典内部排序：FIFO h256x2 相对 direct-fast 字节 −0.10%（win28）/ −0.07%（win0），解码 MP/s 1.12×/1.06×、instr 少 18%/17%，编码 0.82×/0.84×（h128/h256 约 0.97–1.03× direct-fast）；相对 FNV 解码 1.7–1.9×、编码 1.37–1.51×。direct-fast 仅在必须无状态直接映射时使用；FNV direct 仍不建议。
- **决策**：真实 4K 若追求吞吐 → **none**（比 h256x2 解码快约 7–37%、编码快约 78–88%，只多 1.2–2.2% 字节）；若码率敏感且能接受解码约 0.73–0.94× none / 编码约 0.53–0.56× none → **FIFO h256x2**（编码优先可用 h128/h256：字节只多 0.06%，编码快约 10–20%）。direct 不应优先于 FIFO。

### 5.2 photo / noise 应否 none？

**是，必须 none。** photo/nv12、photo/i420、noise/nv12 在所有字典模式下 `INDEX=0`、`lookups=98304`、码流字节与 none 完全相同（photo 908,650 B = 6.9324 bpp；noise 1,671,200 B = 12.7502 bpp）；FIFO 四种查找与 direct 都只是纯开销（photo direct 槽冲突 98,240、FIFO stale 98,048–195,840 次内容校验全部失败）。none 在解码和编码均最快：photo/nv12 dec 2485 vs h256x2 1983 / direct-fast 1645 / FNV 801；enc 1986 vs 903 / 1103 / 575；noise dec 3740 vs 3330 / 2130 / 1271，enc 2680 vs 1203 / 1374 / 651。关闭字典在 GPU/Slice 路径同样应保留为默认。

### 5.3 FIFO 编码优化后是否仍可接受？

**是。** 只有编码器使用哈希桶槽号提示，码流与 linear 完全同一格式；h128/h256/h256x2 编码相对 direct-fast：

- photo/nv12：1.014 / 0.879 / 0.818×；photo/i420：0.893 / 0.909 / 0.813×；UI：0.931 / 1.134 / 1.018×；noise：0.945 / 1.015 / 0.876×；win28/nv12：0.975 / 0.991 / 0.815×；win28/i420：0.971 / 1.027 / 0.904×；win0：1.002 / 0.996 / 0.839×。
- 相对 FNV direct：h256x2 1.30–1.85×，h128/h256 1.19–2.14×（photo/noise 较高、UI 最低）；相对 linear 64 槽：photo 5.6–6.5×、UI 1.91×、真实 4.3–4.9×（绝对 linear enc 仅 157–184 MP/s，h256x2 745–1013 MP/s）。
- 结论：FNV 编码仍远慢于所有哈希 FIFO；FIFO 编码已是与 direct-fast 同量级，h128/h256 基本持平，h256x2 慢 10–18%。若规范只保留一个 FIFO 实现，编码器桶索引可任选（不入码流），解码器一致按写指针；h256x2 以约 10–18% 编码时间换回 1-way 的 0.4–5.8% 命中损失，UI/重复密集内容值得，真实图可用 h256 保编码。

### 5.4 FIFO 桶索引命中损失（与 dict-opt 一致）

| 场景 | linear 命中 | h128 | h256 | h256x2 |
|---|---:|---:|---:|---:|
| ui/nv12 | 15,055 | 14,322（−4.87%） | 14,501（−3.68%） | 15,055（0%） |
| win_img28 | 16,437 | 14,622（−11.04%） | 15,488（−5.77%） | 16,368（−0.42%） |
| win_img0 | 21,554 | 21,143（−1.91%） | 21,334（−1.02%） | 21,542（−0.06%） |

h256x2 在真实 win28 的 16,368 命中仍比 linear 少 0.42%（69 个块，码流多 304 B：5,984,950 vs 5,984,646 linear；win0 多 96 B：4,360,726 vs 4,360,630）；UI 上无损失。所有哈希/stale 候选均经内容校验拒绝，未产生错误 INDEX（测试与统计均验证；photo stale 全部拒绝）。

### 5.5 严格单遍的实测证据

- decoder trace（B 集实现，A 集同）：`gen/photo/nv12` 的 `{2,4,5}` none/h256x2/direct-fast：tags=98,304/98,304、交付 1,572,864/1,572,864 B、区间 81,920、重叠 0、ignored=32768（NV12 栈上 U/V 临时写）；NONE dict 写 0，FIFO h256x2/direct-fast dict 写 98,304/98,304（=DIFF2+DIFF4+DIFF5+RAW=264+91,715+4,277+2,048）。
- `real/win_img28/i420`：`{2,4,5}` none：tags=864,000/864,000、交付 13,824,000/13,824,000、区间 864,000、重叠 0、dict=0；h256x2：dict=706,532/706,532；direct-fast：dict=708,091/708,091；`d5=38,499`。`{2,4}` 对应 dict=706,532/708,091，证明 DIFF5 只是把部分 RAW 变为 durable DIFF5，写序/写指针不变。
- encoder trace：photo/nv12 98,304 spans、908,618+32=908,650 B（`{2,4,5}`）/ 934,280+32=934,312 B（`{2,4}`）；win_img28/i420 864,000 spans、6,057,130+32 B / 6,215,912+32 B；所有 span 从 `dst+32` 连续、无交叉、末地址=out_size、哨兵保留，证明 header total_tags 写头一次且从未回填。
- 短尾/奇数高（37×19 I420）encoder trace 97 blocks、901/933 B（`{2,4}`）与 883/915 B（`{2,4,5}`）同样连续。

## 6. 局限与未解决项

- **负载环境**：两套三轮 loadavg 分别 5.11→5.91 与 4.02→4.63，未取得 dict-opt 式的 <1 安静窗口（本任务期间其它 workflow 持续编译/基准）；CPU4 的 SMT 兄弟 CPU12 也可能被迁入的编译进程占用。MP/s 绝对值的跨轮/跨实现比较不可靠：同程序 `{2,4}` 与 dict-opt 码流/stats 全等、instr/B 比 1.000000–1.000047，但 quiet 集 MP/s 仅 0.747–1.026×（中位 0.864），A 集 0.47–0.869×（中位 0.714）。结论基于码率、instr/B、br-miss/B、P95 与同程序同轮比值；绝对 MP/s 仅供参考，未达到“严格安静独立复测”的标准。
- **吞吐未达 2–4 G**：低争用 B 集 `{2,4,5}` photo/nv12 none 2485 MP/s、UI h256x2 5881、noise none 3740、真实 win28/nv12 1398–1602、win0 1298–1776；真实 4K 仍在 1.3–1.8 G 区间（短于 2 G），分支 miss 0.016–0.022/B、4K 工作集超 L2 是主因；未在真正安静环境验证是否可达 2 G。未测 `{2,3,4}` 等其它策略与共享标签组合。
- **基准范围**：仅 7 个场景（photo nv12/i420、ui/nv12、noise/nv12 1024²；win_img28 nv12/i420、win_img0/nv12 3840×2400）；未在 37 项扩展 corpus 上复测，无真实桌面 UI 截图/视频/人像；未测 alpha/RGBA、RGB24、奇尺寸性能（仅正确性）、Slice、多线程、AVX2/SSSE3/ARM/GPU。
- **DIFF5 实现与格式**：仅集成在当前实验 flags（bit10/bit11）与本 header 实现；prototype 尚无 DIFF5。`{2,4,5}` 与 direct-fast 组合 flags=0xC05 为临时分配（bit10+bit11），定稿前需统一 flag 位与规范；未更新参考实现、行数预算或 2 页规范。lean-hot 的 `{2,4,5}` flags 布局（mask<<12）与本轮 bit10 约定不同，二者码流除头外 payload 相同但不能直接混用；本轮选用与 tiers-fast/prototype 基线兼容的 bit10 约定。
- **无帧级选择器**：按内容选字典/策略的结论是离线按场景评估，未实现帧级自动检测/模式标志；真实内容混合时应由编码器/应用选定 none 或 FIFO。
- **测量精度**：每轮每算子仅 25 样本，P95 尾部估计粗；4K P95 在 B 集仍 7–15 ms 且受宿主抖动；A/B 集的 MP/s 差 15–30%。硬件 perf 计数在虚拟化下不是精确周期归因；branch miss/B 可参考但非严格因果。
- **正确性边界**：截断覆盖 64×64（2 策略×4 模式）与 DIFF5 夹具；fuzz 为采样单字节异或（5,176 次）非穷举；未跑 ASAN/UBSAN；trace hooks 只在 full-geometry SIMD 解码路径，generic/SWAR/scalar 仅靠 roundtrip/三路交叉验证。`Unpack<SIMD>::diff5` 在非 SSE2 构建回退 SWAR，但本轮只构建/测试了 x86-64 SSE2 与 scalar/SWAR 解包交叉（未做 `-U__SSE2__` 全量构建）。
- **FIFO 桶/哈希**：仅试了 h128/h256 1-way 与 h256x2 2-way MRU；h256x2 在真实图命中损失 0.42%/0.06%，win28 比 linear 多 304 B、win0 多 96 B；未试 4-way、开放定址、按内容自适应查找。桶表/哈希仅编码器状态，不影响码流与解码。

## 7. 复现

在 WSL 仓库根 `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`：

```bash
# 构建（测试约 4.5–5 min、基准约 3 min，受并发编译影响）
bash research/qoi-next/dict-tiers/build.sh -O2 all
# 正确性（CPU4）：期望 29632 checks, 0 failures；日志 results/dict_tiers_test.log
taskset -c 4 bin/qoi-next-research/build-dict-tiers/dict_tiers_test
# 主轮 + 低争用复测 + 汇总（run_all 会重新构建；本次实际使用 SKIP_BUILD=1 复用已构建二进制）
bash research/qoi-next/dict-tiers/run_all.sh 3
bash research/qoi-next/dict-tiers/quiet_retest.sh 3
# 仅重算表（主表用 round*.json；quiet 集加 --tag quiet 写 *_quiet.* 与 SUMMARY_quiet.md）
python3 research/qoi-next/dict-tiers/make_tables.py
python3 research/qoi-next/dict-tiers/make_tables.py --tag quiet \
  research/qoi-next/dict-tiers/results/dict_tiers_bench_quiet1.json \
  research/qoi-next/dict-tiers/results/dict_tiers_bench_quiet2.json \
  research/qoi-next/dict-tiers/results/dict_tiers_bench_quiet3.json
```

本次实际运行：2026-12-25 17:07:47–17:10:12 UTC（A 集三轮，loadavg 5.11→5.91）、17:10:53–17:12:51 UTC（B 集三轮，loadavg 4.02→4.63）、17:14:10–17:14:29 UTC（test 重跑，loadavg 3.23→3.17）。`run_all.sh` 支持 `SKIP_BUILD=1` / `SKIP_TEST=1`；`quiet_retest.sh` 独立执行。

## 8. 文件清单

- 实现：`qn_dt_hash.hpp`（QND-H1，原样沿用）、`qn_dt_decode.hpp`（strict 解码器 + 三路 DIFF5 + policy/flags）、`qn_dt_encode.hpp`（strict append-only 编码器 + DIFF5 + policy/flags）；命名空间 `qndt`。
- 测试/基准：`dict_tiers_test.cpp`（trace hooks `QNDT_TRACE`/`QNDT_ENC_TRACE` 仅测试构建）、`dict_tiers_bench.cpp`（28 算子、CPU 绑定、perf、JSON、逐样本校验）。
- 脚本：`build.sh`、`run_all.sh`、`quiet_retest.sh`、`make_tables.py`。
- 结果：`results/dict_tiers_test.log`、`results/ENV.txt`、`results/ENV_quiet.txt`；`results/dict_tiers_bench_round{1,2,3}.json/.log`（A 集）、`results/dict_tiers_bench_quiet{1,2,3}.json/.log`（B 集）；`results/summary.csv`、`streams.csv`、`key_compare.csv`、`baseline_compare.csv`、`SUMMARY.md`（A 集）与 `*_quiet.csv`、`SUMMARY_quiet.md`（B 集）。
- 过程文档：`progress.md`、`REPORT.md`（本文件）。
- 构建产物在 `bin/qoi-next-research/build-dict-tiers/`：`dict_tiers_test`、`dict_tiers_bench`、`qoi_next_proto.o`、`ref_dict_opt/`（未改 dict-opt 头复制用于对照）、`build_test.log`/`build_test2.log`/`build_bench.log`；不入库。
- 本轮未修改 `dict-opt/`、`single-pass/`、`lean-hot/`、`tiers-fast/`、`prototype/` 等目录；未执行 git add/commit/stage。

