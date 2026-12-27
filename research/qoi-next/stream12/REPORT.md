# stream12 报告：C++14 固定历史流式 encoder、单行原位 decoder、显式 workspace 与增量 CRC 提交

任务：task-68；Timeline tree `tree-12baf26830d48f66`；分支 feat-qoi-next；工作范围仅 `research/qoi-next/stream12/` 与 ignored `bin/qoi-next-research/build-stream12/`。实验原型，**未集成正式库**，未 git add/commit/stage。

## 0. 结论（先列实际结果）

| 实际检查 | 结果 | 证据 |
|---|---:|---|
| C++14 核心单头 `stream12_codec.hpp` 严格警告编译 | 通过（无警告） | `g++ -std=c++14 -O2 -Wall -Wextra -Wpedantic` |
| 单元/合成测试 | **2594 checks，0 failed** | [results/unit_results.csv](results/unit_results.csv) |
| YUVA11 0x15 实际 119 流：encoder（默认 staged）逐字节等于参考；history-replay 变体同样逐字节 | **119/119；119/119** | [results/actual_yuva.csv](results/actual_yuva.csv) |
| YUVA 119 解码：9 种 chunk × WholeRaw/RowSink 两种输出模式、每个 item 18 次解码 | **119/119 ×9×2 全过** | 同上；2849 checks,0 failed |
| YUVA 119 负向/容量/commit：4 个 CRC 尾字节翻转、尾随 0x00/0xA5、截断 1/4/half、padding、容量不足、relabel 0x0D | **全过**（padding 适用 104 项全拒；relabel 117 拒/2 纯常量合法） | 同上 |
| I420 flags7 0x01 实际 320 流 encoder（staged+replay）逐字节等于 C99 参考 | **320/320；320/320** | [results/actual_i420_encode_all.csv](results/actual_i420_encode_all.csv) |
| I420 320 全流整块 feed 解码（WholeRaw + RowSink） | **320/320 两种模式均过** | [results/actual_i420_single.csv](results/actual_i420_single.csv) |
| I420 30 项分层实际子集：9 chunk×2 模式 + 全负向 + 容量 | **30/30 全过**（740 checks,0 failed） | [results/actual_i420_full.csv](results/actual_i420_full.csv) |
| 可选 0x0D 对照：YUVA 119 encoder staged+replay 逐字节等于参考 | **119/119；119/119**（1460 checks,0 failed） | [results/actual_yuva_0d.csv](results/actual_yuva_0d.csv) |
| 核心 `new/new[]` 计数（codec 调用区间） | **0 次、0 B**（所有实际与单元运行最大值/总和均为 0） | summary.json；harness 覆写全局 operator new |
| 工作区实际 sizeof/plan | RowEncoder 456B、StreamDecoder 408B、staged plan 70,600B/74,696B… | [results/workspace.csv](results/workspace.csv) |
| 参考重编 SHA 对账 | YUVA15 119/119 SHA=记录 actual；bytes/bits 119/119 | [results/ref_generation_summary.json](results/ref_generation_summary.json) |

**实际 vs 估算**：本报告列出的所有 pass 数、字节数、峰值、sizeof、new 次数都是本轮实际运行/实测；没有使用任何速率/码率估算值，也没有性能、吞吐、RSS、周期或指令数结论。packed/hybrid 仅存在于旧估算列，本层未实现；4:4:4/4:2:2 未实现；本层不新增通用压缩机制。所有素材都是旧设计/回归集（旧 45 + 第十轮新 74；I420 306+14），**不是新留出**；未把第十一轮新 25 或软件图形冒充新自然透明素材。

## 1. 交付物

| 文件 | 内容 |
|---|---|
| `stream12_codec.hpp` | 独立 C++14 单头核心：`RowEncoder`、`StreamDecoder`、显式 workspace、`EncodePlan/DecodePlan`、增量 CRC32、状态/错误码、`EncodeStats/DecodeInfo`。无 STL 容器/异常/堆调用。 |
| `stream12_test.cpp` | 单元/合成/负向/容量/workspace/new 计数 + actual manifest 验证器（mode full/light/single/encode）。 |
| `stream12_cli.cpp` | 文件级 encode/decode 复现小工具。 |
| `refgen_yuva11.cpp` | 测试专用：只读 include `../yuva11/qn_yuva11.hpp` 重编恢复 raw 的参考 0x15/0x0D 流。 |
| `prepare_actual.py` | 从恢复 raw 重建 119 YUVA + 320 I420 参考流到 ignored build；对账记录 SHA/bytes/bits。 |
| `run_actual_shards.py` | 按参考流大小均衡分片并行运行 actual 测试并合并 CSV。 |
| `summarize.py` | 把 results CSV/JSON 汇总为 `results/summary.json`。 |
| `run_all.sh` | 构建 + 参考生成 + 单元 + 实际测试的可复跑脚本（见 §6）。 |
| `FORMAT.md` | 接口/workspace 合同、两种 decoder 输出模式、tentative/commit、CRC/错误/边界与限制。 |
| `results/` | `unit_results.csv`、`actual_yuva.csv`、`actual_i420_encode_all.csv`、`actual_i420_single.csv`、`actual_i420_full.csv`、`actual_yuva_0d.csv`、各 `.summary.csv`、`workspace.csv`、`ref_generation_summary.json`、`summary.json`。 |

## 2. 实现要点（对应任务 P1）

- **默认有界前缀暂存 encoder**：调用方固定 history 65,536 B；默认 staged=true 需要 prefixStage 4,608 B；逐行借用 `push_row(row,len)` 外部每个样本只读一次（`externalReads == raw_bytes` 全项验证）；内部在相等前缀只暂存 ≤9 bit/完整块的 UP-zero 或 pending zero-RUN，确定普通行/常量/重复行后增量写 QNC2 数据。`staged=false` 为历史重放低内存对照，不需 prefixStage，输出逐字节相同。0x01 I420 用 3 平面 COPY_ROW flags7；0x15 YUVA 用 4 平面 ROW RUN+gap8（strictly-shorter 选择，短尾、常量优先、pending run 规则同参考）。对象内 CRC/bit-writer/stage 状态与 group[16] 均在显式 state 内；没有隐藏 history 或整行 67,584 B 暂存。
- **单行原位 decoder**：`DecodeWholeRaw` 直接写调用方整幅 raw，decoder 自有 history=0：UP 读上一行同一偏移旧字节、LEFT 读当前行新写入的 x−1、COPY_ROW 复制上一行、REPEAT_RUN 从上一行复制、CONST_RUN 填行；`DecodeRowSink` 用调用方单行 scratch + 固定 65,536 B history + 行回调，行交付全部 tentative。两种模式输出逐字节回环。
- **流式输入/增量 CRC/提交**：头逐字节早判；payload 解析以 token 为单位，未到齐的 token 回滚到 bit 偏移重试，不写半块；跨 gamma、gap8 body/头、短尾、平面边界、载荷/尾/CRC 任意切分（chunk=1/2/3/7/64、随机 2 seeds、边界 cuts）均通过。CRC32 精确覆盖 `[0..total-4)`，按字节一次计入；TAIL 顺序为 trailing→padding→CRC；**只有 finish() 返回 OK 且全输入完成/长度/补零/全流 CRC/语法都有效才 committed=true**。错误/截断/尾随/CRC/padding/容量不足均不 commit；错误粘滞且拒绝后续 feed；失败/截断不越界（guard 字节全检），CRC 失败时 raw 可已全部 tentatively 写入（甚至 RowSink 已回调所有行）但仍未 commit。
- **显式 workspace**：`EncodePlan/DecodePlan` 给出真实偏移/容量/对齐与去重计算；可单块 carve（`attach` placement new 校验大小/对齐）或调用方分列数组。完整清单与 sizeof 见 [FORMAT.md](FORMAT.md) §3 与 [results/workspace.csv](results/workspace.csv)。

## 3. 实际验证结果（本轮运行）

### 3.1 参考流重建与对账（实际）

- YUVA11 0x15：从恢复后的 119 份 raw（旧 45 在 build-alpha9/round3_alpha_rebuild，新 74 在 build-round10-newdata/raw）用只读 yuva11 参考源码重编：**119/119 重编流 SHA-256 等于 yuva11 记录的实际流 SHA-256；119/119 总字节数与 payload_bits 均等于记录**。0x0D 对照参考也已生成 119 条。
- I420 flags7 0x01：从 306 review-rate8 raw（round6/7/8/8-ui_control）+ 14 round9 video raw 用只读 c99ref11 的 `qnc2_tool/qnref` 的 QNC2 0x01 编码重生成：320/320 成功；其中 c99ref11 记录在 i420_actual/newvideo 的 45 条 qnc2_bytes 全部核对一致。mem10 matrix_yuv9.csv 的 actual_bytes 列为空（0 行非空），因此**不能**作 actual_bytes 对账；未把它写成通过。旧45/new74/306+14 都是设计/回归集，不是新 holdout。
- 原始流/重编参考/编译物只写 ignored `bin/qoi-next-research/build-stream12/`；tracked 只源码、规范、报告、匿名 CSV/JSON/小日志。

### 3.2 YUVA11 0x15 实际 119 流（全量 full suite）

命令：`stream12_test actual --manifest .../actual_yuva.tsv --out results/actual_yuva.csv --suite yuva --mode full`（单进程，实测 2m53.6s；时间仅作运行记录，不是性能结论）。

- 总量：raw 187,906,340 B，参考码流 21,851,087 B（119 条）。
- **encoder**：staged 119/119 逐字节等于重编参考流（进而等于记录 actual SHA）；history-replay 119/119 逐字节相同；`externalReads==raw_bytes` 全部成立；staged/replay 的 new calls 最大与总和均为 0；staged 峰值：stageBytes=48 B（实际流最大）、stageData=64 B、group=16 B、held=1 B（真实数据峰值；对抗上界见 §3.4）。
- **decoder 有效流**：每个 item × 9 chunk 模式（whole、fixed 1、2、3、7、64、random seed 1/2、boundary）× 2 输出模式（DecodeWholeRaw、DecodeRowSink）= 119×18=**2,142 次解码全部通过**；每次校验 final finish OK、committed 仅在 finish 后、过程中从未 committed、输出/回调等于 raw、guard 完整、decode info 的 bits/bytes/total/rows 与 encoder/参考一致、new calls=0。总 feed 调用 88,824,676 次（含所有模式）。YUV raw 回环比对 119/119。
- **负向/异常（全部仅 tentative 不 commit，guard 完整）**：4 个尾 CRC 字节逐个翻转 ×119 全为 ERR_CRC；尾随 0x00 与 0xA5 ×119 全为 ERR_TRAILING；截断缺 1/4/half 字节 ×119 全为 ERR_TRUNCATED；104 个有 padding 位的流全部置未用高位得 ERR_PADDING；全 119 项 capacity（wholeCap raw−1、rowCap w−1、history 65535、inputScratch 1023）全被拒且无越界；所有 CRC/尾随/padding 失败项的 raw 已全部写入（tentatively）但 `committed=false`，RowSink 在 CRC 失败时也交付全部行但未 commit（单元另有直接断言）。
- **relabel 0x15→0x0D + 重算 CRC**：117 个含 gap8 的流全部被拒（ERR_PREFIX/ERR_GRAMMAR，与旧语义一致）；2 个无 gap8 的纯常量流按 0x0D 合法解并回环 raw（旧语法子集，非漏洞）。
- Tally：**2849 checks，0 failed**（actual_manifest 357、actual_encode 1071、actual_decode 357、actual_negative 461、actual_capacity 476、actual_relabel 119、actual_output_stage 8）。
- **decoder 覆盖声明**：YUVA 0x15 的 119 条实际流全部完成 full chunk/负向/容量；这是本轮最完整的一条实际验证链。无 RGBA/RGB 解码。

### 3.3 I420 flags7 0x01 实际 320 流

- **全 320 encoder 对拍**（`actual_i420_encode_all.csv`）：staged 320/320 逐字节等于 C99 参考流；history-replay 320/320 同样逐字节；`externalReads==raw_bytes` 全成立；staged/replay new calls 最大/总和 0；实际 raw 2,078,679,780 B，参考码流 618,922,107 B；stageBytes 峰值 229 B、stageData 峰值 245 B、group 16、held1。Tally **3936 checks，0 failed**（manifest 960、encode 2880、output_stage 96）。outputStage 1/64/257/4096 字节一致检查通过（每个分片前两项；分片并行只影响调度）。
- **全 320 整块 feed 解码**（`actual_i420_single.csv`，为控制运行时间只跑 whole 一个 chunk 模式）：320/320 DecodeWholeRaw + 320/320 DecodeRowSink 全部 finish OK/committed 仅 finish 后/输出回环 raw/guard 完整/new calls 0；Tally **4864 checks，0 failed**（manifest 960、encode 2880、decode 960、output_stage64）。
- **30 项分层实际子集 full suite**（`actual_i420_full.csv`）：14 个视频帧（r9v00..r9v13，全量 video）+ 16 个 review-rate8 项按参考流大小分层抽取（最小 32,338 B 到 8,349,751 B：win08、win09、hphoto01、uic022、uic003、uic037、r8screen04、hscreen10、auto_cam05_f01、auto_cam04_f07、r8game08、game14、hphoto19、r8photo13、hphoto16、r8photo01）。对每个：9 chunk ×2 模式、4 CRC 翻、2 尾随、3 截断、24 项有 padding 全拒、4 容量全拒、OutputStage 校验等全部通过；Tally **740 checks，0 failed**；子集 raw 198,329,730 B，参考 54,037,129 B。
- **I420 decoder 覆盖诚实说明**：全 320 完成了 encoder 双变体逐字节 + 整块 feed 的两种输出模式解码（320/320）；**9 种 chunk（含 chunk=1/2/3/7/64/随机/边界）与完整负向/padding/relabel 未对全部 320 跑完**，只在上述 30 项分层实际子集 + 单元合成维度/图案上完成。全 320 full suite 曾尝试分片但耗时过长而停止（未作为通过计），故不宣称全 320 的任意 chunk/负向覆盖。4:4:4/4:2:2、RGBA/RGB 未实现。
- **可选 0x0D 对照（仅 encoder）**：119 条 old45+new74 的 0x0D 参考流由同一只读 yuva11 参考（syntax=1）生成；本层 0x0D encoder staged 119/119、history-replay 119/119 逐字节一致，externalReads 全部等于 raw_bytes，new calls 最大/总和 0，Tally 1460 checks/0 failed（outputStage 校验 32、encode 1071、manifest 357）。**未**对 0x0D 跑完整 decoder chunk/负向 suite，也未对 0x05 跑实际 119 对拍；因此只声明 0x0D encoder 实际通过，不把它写成完整 0x0D/0x05 回归。

### 3.4 单元/合成/负向/边界实测（2594 checks，0 failed）

- workspace：plan 字段不重叠/对齐/total 覆盖；单块 attach 精确/短块/错对齐；staged=false prefixStage 0；无效维度/限制错误；decode whole plan 无 history/row，rowSink plan 1,024+2×65,536；实测 sizeof 见 §3.5。
- 合成 0x01/0x15 9 种尺寸（1×1..256×64）×6 种图案（零、渐变、全常量行、交替等值行、多行重复、随机）共 108 组：encoder staged OK、replay 逐字节同、externalReads==raw、stage 界内；每组 WholeRaw whole/1/7/random/boundary 与 RowSink whole/random 回环；new calls 0。
- FORMAT 0x15 最小例 W=16,H=1：头 `51 4E 43 32 15 10 01`、总长 20B、payload 69 bit/9 B，回环通过。
- **stage 对抗宽度**：65536×2 交替等值行，I420 与 YUVA 均得到 stageBitsPeak=36,855 bit，stageBytesPeak=**4,607 B**（4095 完整块×9 bit；无短尾时末块全等不需暂存）；groupBytes≤16、held≤1；begin 对 prefixStageCap=4607、historyCap=65535、outputStage=null/cap1 均 ERR_CAPACITY 且 sink 未调用/未发字节；4,608 容量通过；staged/replay 输出相同；整幅解码回环。
- 输出暂存：outputStage=0/1/7/64/257/4096 输出完全相同且 new=0；sink 容量短流返回 ERR_IO 且不越界。
- 行毒化：逐行拷贝到临时 row buffer、push_row 后立即 memset caller 缓冲，最终码流与参考相同、externalReads==raw（证明不保留行指针）。
- 错误/提交：CRC 4 个尾字节翻转→ERR_CRC；trailing→ERR_TRAILING；截断→ERR_TRUNCATED；padding 单 bit→ERR_PADDING；错误后再次 feed/finish 返回同错误（sticky），不 commit；成功路径 feed 不 commit、finish 后 feed 返回 ERR_TRAILING；坏 magic/legacy/flags/unsupported/dim/ULEB 长度/overlong/第4字节；手工合法 CRC 的语法错误：0x15 首行 gap8 pred=1→ERR_PREFIX、gap8 u=0→ERR_GRAMMAR、gap8 gamma k>16→ERR_RUN、gap8 gap跨块→ERR_RUN、0x15首行旧UP→ERR_PREFIX、0x0D嵌套tag15→ERR_GRAMMAR、短尾 RUN→ERR_RUN、Rice q>255→ERR_BITS、tag14 u<4→ERR_GRAMMAR。RowSink CRC 失败交付全部行但未 commit；容量不足全拒且 guard 完整；null/short 输出、缺 sink 拒绝。
- 单元分类计数：workspace 22、encoder_roundtrip 648、encoder_replay 540、decoder_chunks 1080、decoder_rowsink 216、synthetic_example 4、stage_boundary 24、output_stage 8、row_poison 2、negative 16、decoder_tentative 2、decoder_sticky 4、header_errors 12、grammar_errors 9、decoder_capacity 7，合计 2594/0。
- **核心分配**：上述所有 codec 调用区间（attach+begin+push_row(s)+finish / attach+begin+feed(s)+finish）全局 `operator new/new[]` 计数均为 0 次/0 B；实际 119+320 运行 CSV 中 enc/dec new_calls max/sum 全为 0。源码 grep：核心头仅出现两处 placement `new (ptr) T()`（attach，非分配），无 malloc/calloc/realloc/free/vector/string/map。计数为 C++ `operator new` 覆写；未对 libc malloc 做独立链接器插桩，但核心无任何 malloc 调用。

### 3.5 实际 workspace sizeof / plan（x86-64 WSL GCC 16.2.1，`-std=c++14 -O2`；完整见 results/workspace.csv）

| 项 | 实际字节 | 对齐/备注 |
|---|---:|---|
| `sizeof(RowEncoder)` | 456 | align 8；含 CRC 状态、EncoderBitWriter 88、RowBitStage 48、group[16]、EncodeStats 192 等；无内嵌历史/stage 数据 |
| `sizeof(StreamDecoder)` | 408 | align 8；含 CRC 状态、11 B 头缓存、DecodeInfo 120；无内嵌输入/history |
| EncodePlan（Yuva0x15,w=65536,h=64,outputStage=4096）staged=false | 70,088 | totalBytes；stateOff=0 len456 → histOff=456 len65536 → stageOff=65992 len0 → outOff=65992 len4096，total 对齐 70088 |
| 同上 staged=true | 74,696 | 再 +4,608 stage；state456+history65536+stage4608+output4096+padding |
| 不选 outputStage：replay / staged | 65,992 / 70,600 | state+history(+stage) 对齐后 |
| DecodePlan WholeRaw | 1,432 | state408 + inputScratch1024（不含调用方整幅 raw 输出） |
| DecodePlan RowSink maxW=65536 | 132,504 | state408 + scratch1024 + row65536 + history65536 |

**不要把总内存写成 4.6 KiB**：全部必需/可选缓冲与状态见 FORMAT.md §3 的表；history、prefixStage、state、可选 outputStage、decoder inputScratch/row/history 分列计算，接口硬下限：history 65,536、prefixStage 4,608（staged）、decoder inputScratch 1,024、RowSink history 65,536、RowSink row 容量≥W；输出 raw/stream 与调用方行/回调由调用方另计。sizeof/plan 是 ABI 相关实测，不跨平台保证。

## 4. 未完成、限制与诚实边界

1. **原计划四布局未全部完成**：本轮 C++14 流式原型只实现平面 I420 (0x01) 与 YUVA420P (0x15 主，0x05/0x0D 代码支持/对照)；**4:4:4 与 4:2:2 未实现**；RGBA/RGBA32、RGB24 的流式（0x00/0x04）明确返回 ERR_UNSUPPORTED，未实现。C99 整图参考四布局保持原样、预算未动。
2. **I420 decoder 全量任意 chunk/负向未跑全 320**：全 320 只做两个整块 feed 输出模式；full chunk/负向只在 30 项分层实际子集（含全部 14 video）与单元合成几何/图案上通过。不把 30 项写成 320 项。
3. **旧 0x0D/0x05 对照**：0x0D 参考 119 已生成；0x0D encoder staged+replay 对拍 119/119 通过（可选对照）；0x0D/0x05 的完整 decoder chunk/负向 suite 与 0x05 实际对拍未做，不宣称其全面回归通过。
4. **无性能/吞吐/RSS/周期/SIMD/CUDA/AArch64 结论**；本原型逐位读写/逐位 CRC 明显不是优化实现。运行时间仅用于说明复跑成本，不是性能数据。
5. **素材**：119 YUVA / 320 I420 都是旧设计/回归集；本轮新 25 raw 未混入“actual 119”，未生成/宣称新透明自然素材，未做新留出泛化。
6. **API 原型级**：错误码为返回枚举；未集成正式 C99/C++ 库；未冻结为最终规范；未做多线程/并发对象；未做 >65,536 宽；未做 65536×65536 全 raw 上限以上（按 raw<=0xFFFFFFFF 限制拒绝）。
7. **错误时机**：chunk 很小时 feed 可先 NEED_MORE，语法/CRC 错可能在 finish 才报；finish 唯一 commit；feed 永不返回 OK；finish 成功后若再喂非零字节返回 ERR_TRAILING 不撤销既有 committed（调用方不应再喂）。`finish` 前内部 COMPLETE 仍 committed=false（测试断言全过程从无 premature commit）。
8. **环境**：只在 WSL2 x86-64 GCC 16.2.1 C++14 实测；sizeof/plan 依 ABI；其他编译器/架构本轮未测。

## 5. 复跑

```sh
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/stream12/run_all.sh
```
`run_all.sh` 会：编译本目录工具（输出只到 ignored `bin/qoi-next-research/build-stream12/`）、运行 unit、运行 `prepare_actual.py` 重建参考、运行 YUVA119 full、I420 320 encode-only、I420 320 single、I420 30 项分层子集 full、0x0D 119 encode-only 对照，最后汇总 results/summary.json。完整重跑耗时较长（本轮实测：unit <1s；YUVA full 2m54s；I420 encode 12 分片 78s；I420 single 8 分片 111s；I420 full subset 8 分片 85s；0x0D encode 4 分片 7s；参考生成 26s+196s），耗时只是运行记录，不是性能结论。子集 manifest 由 tracked `make_i420_subset.py` 生成。

## 6. 结果索引

- [summary.json](results/summary.json) — 所有实际 tally/覆盖/极值汇总
- [unit_results.csv](results/unit_results.csv) — 2594 checks/0 failed 分类
- [workspace.csv](results/workspace.csv) — 实测 sizeof/plan
- [ref_generation_summary.json](results/ref_generation_summary.json) — 参考重编 SHA/bytes 对账
- [actual_yuva.csv](results/actual_yuva.csv) — 119 条 0x15 full 逐项结果；同名 `.summary.csv` 为 tally
- [actual_i420_encode_all.csv](results/actual_i420_encode_all.csv) — 320 条 0x01 encoder 双变体逐字节
- [actual_i420_single.csv](results/actual_i420_single.csv) — 320 条 0x01 两输出模式整块 feed 解码
- [actual_i420_full.csv](results/actual_i420_full.csv) — 30 条分层实际子集 full（9 chunk×2 模式+全负向+容量）
- [actual_yuva_0d.csv](results/actual_yuva_0d.csv) — 119 条 0x0D 可选 encoder 对照（staged+replay 逐字节）
- 报告编号引用：task-68 / tree-12baf26830d48f66 / stream12。
