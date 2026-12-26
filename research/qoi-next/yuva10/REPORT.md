# YUVA10（QNA9 v2）报告：四平面统一 flags7 的实际码流与 45 项验证

任务：task-50（yuva10），分支 feat-qoi-next，基线 ac9996f。工作目录 E:\Git\qoipp\.agents\worktrees\feat-qoi-next；本报告及源码/结果只写 research/qoi-next/yuva10/，编译物、实际流、上游流写 ignored 的 bin/qoi-next-research/build-yuva10/。未修改 alpha9、yuv9、container9、c99ref、round9-newdata、review-rate9 或任何已提交文档。

## 0. 结论摘要

- 派生并实现 **QNA9 v2 / YUVA10**：magic QNA9、version=2、layout=1(YUVA420P)、flags=0x07、header_bytes=20，固定 20 B 头 + 12 B 尾（与 v1 同为 32 B 开销）。旧 QNA9 v1 保持原义，新旧双向拒绝，不做按版本静默切换语法。
- 四平面 Y→U→V→A 全部调用同一套平面编解码函数与同一 YUV9 flags7 载荷语法：每平面首行无行位，其余每行 1 bit COPY_ROW；短尾（1..15）用 GH_n（非原始样本）；标签 0..7 定宽 {0,2,3,4,5,6,7,8}，8..13 Rice k=0..5，**标签 14 为截断 Rice（替代旧 k=6）**；zero-RUN、块级 LEFT/UP（仅 H_up+5 < H_left 严格取 UP）、每平面/整帧末一次字节补齐。A 为全分辨率直通平面。
- **45 项实际流**（完整字节含头尾）总 **14,344,293 B**，对 QOY4 实际 19,733,097 B：**34 胜 / 0 平 / 11 负**；新 27 项 **23 胜 4 负**（总 8,869,972 B）；r9a25 实际 **129,168 B** vs QOY4 201,684 B（旧 YUVA9 206,364 B）；45/45 项均不大于旧 YUVA9 实际（14,958,975 B）。
- 45/45 项实际字节与 review-rate9/alpha.csv 的 yuva_flags7 估算**逐项相等**（总差 0）；QOY4/QOY3 由未改上游参考重新实际生成并 QOY4 回环 exact，与 alpha.csv 逐项一致。
- C++ 自测 **7,405 checks / 0 failures**；独立 Python 位级解码审计 **4,734 checks / 0 failures**（45/45 流解码回原 raw、逐平面统计一致，SHA/头尾/CRC/上游流全核对）。
- 11 个失败项全部保留并分解：[failure_analysis.md](results/failure_analysis.md)、[failure_analysis.csv](results/failure_analysis.csv)。主要成本来源分组：A 主导（answer/ignore/ribbon/r9a13）、YUV 主导（family/syn_icon_antialiased/r9a05/r9a09/r9a10）、常量平面与行标志开销（两个 flat 256×256）。
- 纯色/常量平面：syn_flat_transparent 实际 146 B、syn_flat_semitransparent 150 B，均大于 QOY4 34 B。v2 没有常量平面/纯色新码；flags7 四平面仅非首行行 COPY 位就 764 bits（95.5 B），不可能压进 33 B。该方向交由 container10 的 QNC2/紧凑容器；本任务未把它伪装成已解决。
- 本报告不做性能、SIMD、CUDA 结论；未测量吞吐/延迟/内存占用峰值。

## 1. 交付物与目录

| 路径 | 内容 |
|---|---|
| [FORMAT.md](FORMAT.md) | QNA9 v2 / YUVA10 逐位规范：容器、四平面语法、标签 14、错误码、版本互拒、边界语义 |
| [qn_yuva10_common.hpp](qn_yuva10_common.hpp) | QNA9 v2 常量/头构造/CRC/Status/小端工具 |
| [qn_yuva10.hpp](qn_yuva10.hpp) | C++ 参考编解码：四平面共用的 encodePlane/decodePlane、流式 encodeYuva10/decodeYuva10 |
| [yuva10_buffers.hpp](yuva10_buffers.hpp) | 缓冲封装（向量 sink、BufferRowSource、alloc 解码） |
| [yuva10_tool.cpp](yuva10_tool.cpp) | CLI：encode / decode / verify（仅 YUVA420P v2） |
| [yuva10_test.cpp](yuva10_test.cpp) | 自测、负向、版本互拒、截断、边界、统计一致、单遍读取审计 |
| [yuva10_compare.cpp](yuva10_compare.cpp) | 45 项实际流对比驱动：v2 + 未改上游 QOY4/QOY3 + oracle 核对 |
| [yuva10_py.py](yuva10_py.py) | 独立纯 Python 位级解码器（仅审计/逐块归因，不参与编码） |
| [verify_artifacts.py](verify_artifacts.py) | 独立 SHA/头尾 framing/上游流/逐平面统计/Python 解码回环审计 |
| [summarize.py](summarize.py) | 生成 summary.csv/json/md 与 failure_analysis.csv/md（中文） |
| [build.sh](build.sh) / [run_all.sh](run_all.sh) | 构建与一键复跑 |
| [results/](results/) | 全部小型 CSV/JSON/日志：比较、逐平面统计、清单、汇总、失败分解、审计 |

编译物和实际码流（ignored，不在 tracked 目录）：

- bin/qoi-next-research/build-yuva10/yuva10_test、yuva10_tool、yuva10_compare、obj/、logs/。
- bin/qoi-next-research/build-yuva10/streams/<set>/<id>.qna9v2-yuva：45 个 v2 实际完整流（135 文件中的 45 个）。
- bin/qoi-next-research/build-yuva10/streams/upstream/<id>.qoy4 与 .qoy3：90 个上游实际流；另 streams/{legacy15,round8_alpha,round9_holdout} 子目录。
- 原始语料只读引用 alpha9/items_alpha9.tsv 所列 raw（build-alpha9/round3_alpha_rebuild、build-alpha9/round8_alpha、data/round9/alpha），未复制到 tracked 目录。

## 2. QNA9 v2 位级格式

### 2.1 容器

20 B 头：偏移 0..3 为 ASCII QNA9（51 4E 41 39）；4=version 必须 2；5=layout 必须 1（YUVA420P）；6=flags 必须 0x07（bit0 SHORT_TAIL_GH、bit1 TAG14_TRUNCATED_RICE、bit2 ROW_COPY 全开，其它位 0）；7=header_bytes 必须 20；8..11 width u32 LE；12..15 height u32 LE；16..19 header_crc32（CRC-32/ISO-HDLC over bytes 0..15）。

12 B 尾：payload_bits u64 LE（实际位流位数，不含补零） + payload_crc32 u32 LE（over 全部载荷整字节，含最后字节的补零位）。总长必须恰为 20 + ceil(payload_bits/8) + 12，允许尾随=ERR_TRAILING、截短=ERR_TRUNCATED；最后载荷字节高于 payload_bits%8 的未用位必须为 0（ERR_PADDING）。整帧四平面写完后才补齐到整字节，不按平面/行对齐。

原始布局：Y(W×H) | U(cw×ch) | V(cw×ch) | A(W×H)，cw=ceil(W/2)，ch=ceil(H/2)；A 全分辨率 straight alpha，位于 V 之后，不参与 Y/U/V 预测，反之亦然。编码读取顺序 Y 全部行 → U → V → A。W,H ∈ [1, 1<<24]。

### 2.2 平面语法（四平面相同，等价 YUV9 flags=7）

- **整行 COPY**：y=0 不写行位；y>0 先写 1 bit：整行与同平面上一行逐字节相同写 1，不再写该行其它位；否则写 0 后按块编码。编码器读入当前行与缓存上一行比较，单遍完成。
- **块切分**：完整 16 样本块 + 至多一个短尾 n=1..15。短尾启用 SHORT_TAIL_GH（GH_n，**不是**原始 8-bit 样本）；短尾前先 flush 零 RUN；短尾即使左残差全零也不并入 RUN。
- **LEFT**：块首 prev=(x==0 ? 0 : 前一样本)，块内逐样本更新；u=ZigZag(int8(s−pred))，u∈[0,255]。UP 仅 y>0，u=ZigZag(s−above)。
- **零 RUN**：完整块 16 个 LEFT 残差全零进入 pending RUN（不与 UP 比较）。flush：每 256 块写 13 bit（1111 + 0 + 8-bit 255）；余数 r≥4 写 13 bit（1111 + 0 + 8-bit r−1）；余数 1..3 写 r 个 4-bit 0000。RUN 不跨行、不含短尾。
- **GH(n)**：m=OR(u)；W(m)=0（m=0）/2（m<4）/3（m<8）/4（m<16）/5（m<32）/6（m<64）/7（m<128）/8（≥128）。候选载荷位：定宽 n·W(m)（标签 0..7 对应 {0,2,3,4,5,6,7,8}）；Rice k=0..5：n·(1+k)+Σ(u>>k)（标签 8..13，写 q=u>>k 个 0、1 bit、k bit 余数）；标签 14 截断 Rice：u<4 写 u 个 0 再 1 bit，u≥4 写 **4 个 0 再 8 bit u**，Σ(u<4?u+1:12)。
- **并列选择**：定宽优先，其次较小 k，最后标签 14（仅严格更小才替换）。编码选择不影响解码，解码只读 4 bit 标签。v2 **没有**普通 Rice k=6。
- **UP**：仅在完整块非全零 LEFT 或短尾时比较；仅当 H_n(uU)+5 < H_n(uL) 严格取 UP，否则 LEFT（相等选 LEFT）。UP 写 5 bit 前缀 1111+1，再写 4-bit body 标签 0..14 + 载荷（长度 n=16 或短尾 n）。嵌套标签 15 → ERR_NESTED；首行 UP → ERR_PREFIX。
- **短尾**：用同一 H_n 与 +5 判据；y=0 只能 LEFT。
- **上界**：encode_bound_yuva10(W,H)=32+2*raw_bytes+1024；实际按最小编码，不承诺任意输入都不大于 v1 或 QOY4。

### 2.3 标签 14 歧义裁定（已向 lead 确认）

任务消息初稿写「u>=4 tag=14 + 8bit u-1」。经核对 yuv9 FORMAT 与 yuv9_codec.hpp 位级实现：u≥4 是 **4 个 0 后 8-bit u 本身**（u∈[4,255]），不是 u−1；u<4 为 u 个 0 后 1 bit。解码读到 4 个 0 后取 8 bit，若值 <4 必须返回 **ERR_TAG14_CANONICAL**。lead 已明确以 yuv9 位级定义为准。两种写法码长同为 12 bit，故不影响 14,344,293 字节估算，但影响逐位互操作，必须按本实现。

### 2.4 与旧 QNA9 v1、YUV9 的区分

| 格式 | magic | version | layout | flags | 容器 | 载荷 |
|---|---|---:|---:|---:|---|---|
| QNA9 v1 (alpha9) | QNA9 | 1 | 0=RGBA32 / 1=YUVA420P | 0x01 | 20+12 B | RGBA QOI 码 / YUVA 原始短尾、Rice k=0..6、行 COPY |
| **QNA9 v2 (yuva10)** | QNA9 | **2** | **1=YUVA420P** | **0x07** | 20+12 B | 四平面 flags7（短尾 GH、标签14截断Rice、行COPY） |
| QNY9 (yuv9) | QNY9 | 2 | 0=I420 | 0..7 | 20+12 B，header raw_size，整流 CRC | I420 三平面；flags=7 时 Y/U/V 与本 v2 同语义但容器/CRC 不同 |

双向拒绝（测试实测）：

- 旧 v1 真实 YUVA 流 → v2 解码返回 ERR_VERSION。
- v1 流仅把 version 改 2 并重算 header CRC（layout=1,flags=0x01）→ v2 返回 ERR_FLAGS（不会按 flags7 解旧载荷）。
- v2 真实流 → 未改 alpha9 v1 解码器返回 ERR_VERSION。
- v2 流仅把 version 改 1 并重算 CRC（flags=0x07）→ 旧 v1 解码器返回 ERR_FLAGS。
- v1 RGBA32 头（version=1,layout=0）→ v2 ERR_VERSION；version=2、layout=0/flags=7 → ERR_LAYOUT。
- 其它 magic（QNRG/QNRY/QNY8/QNY9/QNC2 测试字节）→ ERR_MAGIC；version 1/3 → ERR_VERSION；layout 0/2 → ERR_LAYOUT；flags ∈ {0,1,2,3,4,5,6,8,0x0F,0xFF} → ERR_FLAGS；header_bytes 19/21 → ERR_HEADER_BYTES。
- v1 原始流在原 v1 解码器仍可回环 exact（测试 sanity），v1 未被改写。

### 2.5 错误码与校验顺序

Status 0..22：0 OK、1 ERR_ARG、2 ERR_RAW_SIZE、3 ERR_CAPACITY、4 ERR_MAGIC、5 ERR_HEADER_CRC、6 ERR_VERSION、7 ERR_HEADER_BYTES、8 ERR_LAYOUT、9 ERR_FLAGS、10 ERR_DIMENSIONS、11 ERR_TRUNCATED、12 ERR_TRAILING、13 ERR_PAYLOAD_CRC、14 ERR_PADDING、15 ERR_BITS、16 ERR_OVERFLOW、17 ERR_PREFIX、18 ERR_RUN、19 ERR_QOI_CODE（v2 不使用，保留编号）、20 ERR_IO、21 ERR_NESTED、22 **ERR_TAG14_CANONICAL**。

校验顺序：null→ERR_ARG；len<4→ERR_TRUNCATED；magic→ERR_MAGIC；len<20→ERR_TRUNCATED；header_crc32→ERR_HEADER_CRC；version≠2→ERR_VERSION；header_bytes≠20→ERR_HEADER_BYTES；layout≠1→ERR_LAYOUT；flags≠0x07→ERR_FLAGS；尺寸→ERR_DIMENSIONS；len<32→ERR_TRUNCATED；tail 字段、payload_bits 溢出→ERR_OVERFLOW；长度是否恰配→ERR_TRAILING/ERR_TRUNCATED；payload CRC→ERR_PAYLOAD_CRC；padding→ERR_PADDING；raw 容量查询/不足→ERR_CAPACITY（先返回所需 raw_len）；载荷解码（ERR_BITS/ERR_PREFIX/ERR_NESTED/ERR_RUN/ERR_TAG14_CANONICAL）；解码完 bitsRead≠payload_bits→ERR_BITS。任何严格前缀必须非 OK。

## 3. 实现要点

- 四平面共用 encodePlane(pw, ph, source, bw, prevRow, curRow, ps) 与 decodePlane(br, pw, ph, plane, prevRow, curRow, ps)；encodeYuva10/decodeYuva10 只用 pws={W,cw,cw,W}、phs={H,ch,ch,H} 调用四次。Y/U/V/A 没有各自的语法分支，只有尺寸与顺序。
- 单遍：每平面每行只从 RowSource 读取一次（测试 AuditSource 核对调用次数=2H+2ch、每次长度恰等、消费全部 raw 字节一次；Y→U→V→A 顺序）。当前行与缓存上一行比较后在同一缓冲写行 COPY 位，不重读输入、不预扫描整帧、不回填头。
- 固定缓冲：两条 width 字节行缓冲（U/V 复用，宽≤W）+ 64 KiB 输出缓冲 + 常量状态；头先写一次，载荷只追加，finish 写 12 B 尾。
- 统计 YuvaStats：plane[4].payloadBits、rowFlags、rowCopiedRows、fullBlocks、tailBlocks、tailSamples、tailUpBlocks、leftBlocks、upBlocks、zeroRunBlocks、leftFixed[8]/leftRice[6]/leftTag14、upFixed[8]/upRice[6]/upTag14、tailFixed[8]/tailRice[6]/tailTag14、runShortTags/runLongTokens/runTokens256/runSegments/maxRunBlocks；总 payloadBits/payloadBytes/padBits/totalBytes。编码与解码填同一组字段，测试与 compare 逐字段相等。
- 编码确定性：同一 raw 重编码逐字节相同；无时间/随机/环境依赖。

## 4. 自测、负向与独立审计

C++ 自测 [yuva10_test.cpp](yuva10_test.cpp)（WSL g++ 16.2.1，编译日志 build-yuva10/logs/build.log）：

| 套件 | 结果 |
|---|---|
| gh-planner 单元（零块、并列规则、tag14 胜出、n=1..15 短尾） | 22 checks / 0 failures |
| tag14 逐位见证 | 9 checks / 0 failures |
| 矩阵往返（25 尺寸 × 6 图案 =150；width 1..34 × height {1,2,3} × 2 图案 =204；共 354 例，双次编码确定性 + 往返 + 逐字段统计一致） | 354/354 roundtrip，mode_mismatch=0；合计 6,726 checks / 0 failures |
| 单遍读取审计（17×5、65×65、33×3） | 12 checks / 0 failures |
| 头/CRC/容量/版本/layout/flags/尾随/语法负向 | 51 checks / 0 failures |
| 与未改 v1 alpha9 编解码器双向版本互拒 | 11 checks / 0 failures |
| 严格前缀截断（9×3、17×5、33×7 每个所有 cut） | 574 checks / 0 failures |
| **合计** | **7,405 checks / 0 failures**（results/verification_core.json） |

**tag14 逐位见证**：W=16,H=1，Y 行全 100 → uL=[200,0×15]，选标签 14；U/V 各为 8-wide 全零短尾固定宽 0；A 为全零完整 RUN 短标签 0000。实际 payload 6 字节 = 0E C8 FF 7F 00 00，43 bits，总 38 B；断言 Y=31 bits（4 tag + 4 个 0 + 8-bit u=200 + 15×1 bit u=0）、U/V/A 各 4 bits、leftTag14=1、A runShortTags=1、payloadBits=43，解码回环与统计一致。

**负向覆盖（实际结果）**：首行 UP→ERR_PREFIX；RUN 跨行→ERR_RUN；短尾位置 RUN→ERR_RUN；UP 内嵌套标签 15→ERR_NESTED；标签 14 转义 u=3→ERR_TAG14_CANONICAL；标签 14 转义 u=4 可正常解码（Y 行重建为 2）；Rice k=0 一元码 q>255→ERR_BITS；Rice k=5 得 u=256→ERR_BITS；非零补位→ERR_PADDING；payload_bits 过小→ERR_BITS；容量查询/不足→ERR_CAPACITY；头 CRC、payload CRC、magic、version、header_bytes、layout、flags、header 维度 0/超限、payload_bits 溢出、旧 magic、尾随字节、raw size/null raw/宽 0 等均命中预期错误码。574 条严格前缀全部拒绝。互拒细节见 §2.4。

**独立 Python 审计**（[verify_artifacts.py](verify_artifacts.py) + [yuva10_py.py](yuva10_py.py)，不复用任何 C++ 代码；结果 results/artifact_audit.json / .log）：

- 全量 4,734 checks / 0 failures（若只做 framing/SHA/raw/上游核对为 1,899 checks / 0 failures）。
- 45 个实际 v2 流文件：重算 SHA-256 与 manifest/comparison 一致；独立解析 20 B 头与 12 B 尾，逐项核对 magic/version=2/layout=1/flags=0x07/header_bytes=20/宽高/header CRC，total=32+ceil(bits/8)，payload CRC，padding 高位为 0，payload_bits=四平面 bits 之和。
- 45 个原始 raw 重算 SHA/长度公式一致；90 个上游 QOY4/QOY3 实际流重算 SHA 与字节数一致。
- 45/45 v2 流用独立纯 Python 位级解码器解回 raw，SHA-256 与原 raw 逐项相同；逐平面 payload bits 及 14 个计数器（row_flags/row_copied_rows/full_blocks/tail_blocks/tail_samples/tail_up_blocks/left_blocks/up_blocks/zero_run_blocks/run_short_tags/run_long_tokens/run_tokens256/run_segments/max_run_blocks）与 plane_stats.csv 一致。
- 45 项实际总字节 14,344,293；总 payload bits 114,742,626；逐项 pad 合计 198 bits（24.75 B）；固定 45×32=1,440 B，故 1,440 + ceil 合计 = 14,344,293。

## 5. 45 项实际结果（完整流含头尾，均实际生成/回环/核对）

上游 QOY4/QOY3：用仓库未改的 benchmark/qoy_ref.c + benchmark/qoypp_bench_image.cpp 在本任务 compare 中实际重新编码完整 QOY 流；QOY4 逐项回环 blocks exact；QOY4 总 19,733,097 B、QOY3 总 15,578,710 B，逐项字节与 alpha.csv 的 qoy4/qoy3 一致。QOI RGBA 不在本任务范围。

| 集合 | 项数 | 胜/平/负 | 实际 v2 总字节 | QOY4 实际 | 旧 YUVA9 实际 | review flags7 估算 | v2−估算 | v2≤旧YUVA9 |
|---|---:|---|---:|---:|---:|---:|---:|---:|
| legacy15 | 15 | 8/0/7 | 913,738 | 1,291,191 | 1,086,783 | 913,738 | 0 | 15/15 |
| round8_alpha | 3 | 3/0/0 | 4,560,583 | 6,823,870 | 4,627,646 | 4,560,583 | 0 | 3/3 |
| round9_holdout（新27） | 27 | 23/0/4 | 8,869,972 | 11,618,036 | 9,244,546 | 8,869,972 | 0 | 27/27 |
| **全部 45** | **45** | **34/0/11** | **14,344,293** | **19,733,097** | **14,958,975** | **14,344,293** | **0** | **45/45** |

- 胜负判定：v2 实际 < QOY4 实际为胜，= 为平，> 为负；45 项无平局。
- 实际总字节相对 QOY4：−5,388,804 B；胜项合计差 −5,406,422 B，11 个负项合计差 +17,618 B（负项本身总字节 97,778 B）。
- r9a25（1208×1224）：v2 实际 **129,168 B** = 20 B 头 + 129,136 B payload（1,033,085 bits，3 bits 补零）+ 12 B 尾；Y/U/V/A = 485,602 / 31,594 / 29,857 / 486,032 bits。QOY4 201,684 B，旧 YUVA9 206,364 B，review 估算 129,168 B，胜。SHA-256 见附录。
- 45/45 实际 == review-rate9 yuva_flags7 估算（逐项差 0）；45/45 实际 ≤ 旧 YUVA9 实际；45/45 oracle_match（v2 估算、QOY4/QOY3 实际、旧 v1 实际均对账）。
- 四平面总 bits：Y 69,107,849（60.23%）、U 12,491,719（10.89%）、V 11,970,717（10.43%）、A 21,172,341（18.45%）；payload 合计 114,742,626 bits。
- 逐项 actual/Δ/判定/SHA/平面 bits/旧 v1/估算见 [summary.csv](results/summary.csv)；原始对比全列见 [comparison.csv](results/comparison.csv)；逐平面模式计数见 [plane_stats.csv](results/plane_stats.csv)；实际流相对路径/字节/SHA/raw 路径见 [manifest.csv](results/manifest.csv)。

## 6. 11 个失败项分解（全部保留）

失败定义：v2 实际完整流 > QOY4 实际完整流。分解使用的 A 成本是**候选 A 平面精确 bits/8**，YUV 成本是 Y+U+V 精确 bits/8；QOY4−QOY3 是未改上游有无 alpha 的边际差（含联合编码/容器影响），仅作诊断，不能当作纯 A 成本。恒等式：Δ = (YUV成本 − QOY3) + (A成本 − (QOY4−QOY3)) + (32 + pad/8)。以下 B 值为精确位折算的十进制值。

| 项 | 分类 | Δ vs QOY4 | Y bits | U bits | V bits | A bits | YUV成本 B | QOY3 B | YUV−QOY3 B | A成本 B | QOY4−QOY3 B | A−边际 B | 32+pad B |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_answer | A主导 | 177 | 16360 | 3589 | 2932 | 15971 | 2860.125 | 2972 | −111.875 | 1996.375 | 1740 | +256.375 | 32.5 |
| real_icon_ignore | A主导 | 736 | 18662 | 3590 | 2883 | 18153 | 3141.875 | 2853 | +288.875 | 2269.125 | 1854 | +415.125 | 32.0 |
| real_icon_ribbon | A主导 | 3564 | 58665 | 14281 | 12287 | 57020 | 10654.125 | 9017 | +1637.125 | 7127.5 | 5233 | +1894.5 | 32.375 |
| real_icon_family | YUV主导 | 6320 | 61686 | 26540 | 26432 | 62945 | 14332.25 | 10182 | +4150.25 | 7868.125 | 5731 | +2137.125 | 32.625 |
| syn_icon_antialiased | YUV主导 | 5957 | 149679 | 49568 | 46373 | 38888 | 30702.5 | 21269 | +9433.5 | 4861.0 | 8370 | −3509.0 | 32.5 |
| syn_flat_transparent | 常量平面/行标志 | 112 | 299 | 171 | 171 | 268 | 80.125 | 32 | +48.125 | 33.5 | 2 | +31.5 | 32.375 |
| syn_flat_semitransparent | 常量平面/行标志 | 116 | 299 | 171 | 171 | 299 | 80.125 | 32 | +48.125 | 37.375 | 2 | +35.375 | 32.5 |
| r9a05 | YUV主导 | 54 | 1817 | 551 | 566 | 2021 | 366.75 | 306 | +60.75 | 252.625 | 292 | −39.375 | 32.625 |
| r9a09 | YUV主导 | 26 | 2155 | 702 | 685 | 2214 | 442.75 | 405 | +37.75 | 276.75 | 321 | −44.25 | 32.5 |
| r9a10 | YUV主导 | 20 | 2618 | 774 | 678 | 2005 | 508.75 | 487 | +21.75 | 250.625 | 285 | −34.375 | 32.625 |
| r9a13 | A主导 | 536 | 26082 | 171 | 171 | 47801 | 3303.0 | 4514 | −1211.0 | 5975.125 | 4261 | +1714.125 | 32.875 |

跨平面重复与逐块归因（详见 [failure_analysis.md](results/failure_analysis.md) 与 [failure_analysis.csv](results/failure_analysis.csv)）：

- **A 主导**：real_icon_answer（A 多 256.375 B，YUV 反少 111.875 B；A=0 77.2%，但 Y 仅 8.15% bits 在全透明块，91.17% 在混合/边缘块）、real_icon_ignore（A +415.125、YUV +288.875）、real_icon_ribbon（A +1894.5、YUV +1637.125）、r9a13（A +1714.125、YUV −1211；A 占 payload 64.4%，A=0 82.1% 但 Y 全透明块 bits 31.49%、混合 64.37%）。r9a13 的 A 从 v1 92185 bits 降到 v2 47801 bits。
- **YUV 主导**：real_icon_family（YUV +4150.25，A +2137.125；U/V 无 128 中性、U==V 字节 0%）、syn_icon_antialiased（YUV +9433.5，A 反少 3509；Y 的 bits 69.44% 在全不透明块、8.09% 全透明、22.13% 混合；U/V 128 仅约 7%）、r9a05/r9a09/r9a10（YUV +60.75/+37.75/+21.75，A 反少 39.375/44.25/34.375；30×30 小图，U/V 仅 15 宽且 128 中性占 73–88%，U==V 字节 75–89%、4–7/15 行相同；Y bits 95%+ 在混合 alpha 块）。这三个小精灵和 syn_icon_antialiased 的 A 已优于 QOY 边际，继续压 alpha 无收益；值得看 YUV 小块/短尾/行标志或跨平面引用。
- **跨平面重复**：r9a13 的 U、V 整平面相同且全为 128（128/128 行、100% 字节，U/V 各仅 171 bits = 127 行标志 + 44 bits 首行）；若允许平面引用最多省约 21.4 B，远小于其 A 差距 1714 B。r9a05/09/10 的 U/V 高度中性且 U≈V（字节 75–89% 相同，4–7/15 行相同，128 占 72.9–88.0%）；family 的 U/V 完全无 128（0%）；所有 11 项 Y==A 整行相等均为 0。U/V 重复单独不足以抹平差距。
- **常量平面 256×256**：两个 flat 项四平面除首行外每行都被 COPY_ROW（255/127/127/255），行标志共 764 bits=95.5 B，占 payload 909 bits 的 84%；首行块仅 44/44/44/13 bits（transparent 四平面常量 Y=47,U=132,V=126,A=0）或 44/44/44/44（semi: Y=81,U=149,V=111,A=128）。QOY4 34 B；v2 实际 146 B / 150 B（旧 v1 为 168/181 B）。这属于容器/常量平面编码问题（container10 的 QNC2 方向），不在 v2 flags7 内解决；v2 的结论仅是相对旧 YUVA9 不增大。
- 负项全部保留，没有删除、替换、调参或按图选 schema；未能靠 flags7 胜出的 flat 项和真实图标即是剩余问题清单。

## 7. 复现

WSL（Ubuntu）在仓库工作树根运行：

    bash research/qoi-next/yuva10/run_all.sh

流程：build.sh（g++/gcc 16.2.1；-O2 -std=c++14，链接未改 qoy_ref.c 与 qoypp_bench_image.cpp）→ yuva10_test --out results/verification_core.json → yuva10_compare --root . --items research/qoi-next/alpha9/items_alpha9.tsv --results research/qoi-next/yuva10/results --dump bin/qoi-next-research/build-yuva10/streams --oracle bin/qoi-next-research/review-rate9/alpha.csv → summarize.py → verify_artifacts.py（含纯 Python 位级解码全 45 项）。环境记录 results/ENV.txt。

单独构建与 CLI（供 newdata10 等只读调用）：

    bash research/qoi-next/yuva10/build.sh
    bin/qoi-next-research/build-yuva10/yuva10_tool encode --width W --height H --raw yuva420p.raw --out out.qna9v2-yuva
    bin/qoi-next-research/build-yuva10/yuva10_tool verify --width W --height H --raw yuva420p.raw --stream out.qna9v2-yuva --stats
    bin/qoi-next-research/build-yuva10/yuva10_tool decode --stream out.qna9v2-yuva --out decoded.raw

raw 输入必须为 Y(W×H)|U(cw×ch)|V(cw×ch)|A(W×H) 连续四平面。--layout 可省略；若给必须 yuva420p。CLI 只有 QNA9 v2；旧 v1 流交给 v2 CLI 会以 ERR_VERSION 失败（不会静默改写）。

## 8. 边界、限制与未做事项

- 45 项是**已用过的回归集**（第九轮审阅明确不可冒充新留出）；newdata10 的新 74 项留出应由 lead/newdata10 用本 CLI 独立生成与评估，本报告未声称任何新留出泛化结果。
- 结果均为样本内实际字节；不保证任意输入 v2 都不大于旧 v1 或 QOY4（例如标签14替换 k=6 在个别块上可能更贵；编码器按最小候选选，但语法集合不同）。本任务只验证这 45 项 45/45 ≤ 旧 YUVA9。
- 未实现常量平面/纯色码、跨平面引用、RGBA 容器；这些分别属 container10/QNC2、后续研究与本任务外 RGBA10。本任务不修改它们。
- 未做性能/吞吐/延迟/SIMD/CUDA 结论；只报告了逻辑工作内存（两行缓冲 + 64 KiB 输出缓冲）与单遍读取审计。
- FORMAT 冻结：qoi-next/yuva10/FORMAT.md（QNA9 v2, version 2, layout 1, flags 0x07）。C99 统一核心（c99ref10）、固定内存原型（mem10）、容器 QNC2（container10）复用本规范时以其独立实现与报告为准；本报告中的 C++ 参考、45 项实际流与 SHA 是它们的逐字节对照基线。

## 附录 A. 45 项逐项 actual / Δ / 判定 / SHA-256（实际完整流；完整列见 summary.csv）

| 项 | 集合 | 实际 v2 B | QOY4 B | Δ vs QOY4 | 判定 | 旧YUVA9 B | Δ vs 旧YUVA9 | SHA-256（v2 完整流） |
|---|---|---:|---:|---:|---|---:|---:|---|
| real_icon_answer | legacy15 | 4889 | 4712 | 177 | loss | 8743 | -3854 | 77077fa5d5c837fba20e47395af76f141a75c6f5b8a9d20eadf462fa0ddb8fe4 |
| real_icon_ignore | legacy15 | 5443 | 4707 | 736 | loss | 8253 | -2810 | debc552149831f1127496f010aed1567bbc66d210ff1acc55aa8bdd218a368de |
| real_icon_ribbon | legacy15 | 17814 | 14250 | 3564 | loss | 30016 | -12202 | e0d11e8d3eb08d233f4412256a8854fc1f8673e576d97c8696dc10aa606eb8cc |
| real_icon_family | legacy15 | 22233 | 15913 | 6320 | loss | 35669 | -13436 | e636943d9a34d4c5ef59d460fbac31ad53f2b6f5e1574076a289f23c6a58830a |
| real_icon_tinytile | legacy15 | 17422 | 23336 | -5914 | win | 26588 | -9166 | 6e00bf667ef94a722dae0b7ec24fa5e6b8b18cdd13d5a500ea67830c21c73406 |
| real_icon_splash | legacy15 | 62874 | 80191 | -17317 | win | 74747 | -11873 | f6e93bc943ecc19a04eb5f712bc432cd9dadfd6c9313c80f7352ac63d127cf3c |
| real_icon_icecream | legacy15 | 164638 | 198239 | -33601 | win | 208574 | -43936 | 8656931d8072100d23eb8aae2112c97d6e5c4090a249d51ec9a27063b67df550 |
| real_ui_card_paused | legacy15 | 48563 | 54175 | -5612 | win | 56715 | -8152 | 5ec6fce9d05bd34b6b95658741958555a81322f31b800e0fae6b29741e6482d0 |
| syn_text_strip_aa | legacy15 | 116424 | 147705 | -31281 | win | 156723 | -40299 | e207686587b3b3fc7eefc5b84550e46cdbc094b1567633974beb66dd6bfb0cb2 |
| syn_alpha_ramp | legacy15 | 173395 | 329364 | -155969 | win | 173419 | -24 | 4091c5a88fbc45115868f9ae2e4b27a7f09581cd312646c8843a17c0716ff4bb |
| syn_alpha_radial | legacy15 | 204855 | 339462 | -134607 | win | 204878 | -23 | bca8f7e14fe6602d5c6577d041be4362185682ff94af963db2d0c5c4fff041aa |
| syn_sprite_flat | legacy15 | 39296 | 49430 | -10134 | win | 57315 | -18019 | 619e72ede68977cbbb14acac9724453bdef54b47cfb3112b3f4b8a038c628d43 |
| syn_icon_antialiased | legacy15 | 35596 | 29639 | 5957 | loss | 44794 | -9198 | 9edf63b7c86cb844c4c3e3702de1361d1929466a4267d302f501bce6fcc3f612 |
| syn_flat_transparent | legacy15 | 146 | 34 | 112 | loss | 168 | -22 | 714c4ca3e46defaec9828641f1ca7b45d6658478578c94164fff191021becbf2 |
| syn_flat_semitransparent | legacy15 | 150 | 34 | 116 | loss | 181 | -31 | ba8924c94d8ff151758e5f574dfd12314f8f870aa1b57b9f8e9bcf132f81b60b |
| r8win00 | round8_alpha | 504539 | 592638 | -88099 | win | 516689 | -12150 | 04c95da0fef6bc0c6d636a9d04335c03aaaf1509dffdab9ef962bcf26b9a6b00 |
| r8game09 | round8_alpha | 1824968 | 2963170 | -1138202 | win | 1836357 | -11389 | 3de550e6c49d5c181d514e0a5d693b25a3e0f796a0b7ec8f935729f038919a36 |
| r8game11 | round8_alpha | 2231076 | 3268062 | -1036986 | win | 2274600 | -43524 | a330521f96f416ed3f009cb2f63d9ddcb76530c43f4811a51bd41e87fbabed24 |
| r9a00 | round9_holdout | 1231114 | 1611361 | -380247 | win | 1252698 | -21584 | 3e08b6a0f1bf5f787fe878a2938fe3291b54a0289ceeaf086bb57052b54b3067 |
| r9a01 | round9_holdout | 1603480 | 1931666 | -328186 | win | 1644726 | -41246 | a7d46e1adcc0b8c312d9aebd7a7e20bd151ca6e60fa09768674b59ec99629d3e |
| r9a02 | round9_holdout | 1728350 | 2058202 | -329852 | win | 1760791 | -32441 | 77cb10a65d34ecb7238b90b2a9889b5268c248c5e7562988886f81dde53f2570 |
| r9a03 | round9_holdout | 1151871 | 1522475 | -370604 | win | 1172012 | -20141 | 4b275c1cc3a65abfbac6a7b867be355ced6d136bd91dd5d677d79ae441c1842f |
| r9a04 | round9_holdout | 870 | 922 | -52 | win | 1744 | -874 | 822f612da63049c6b7cad94aca9bcf9d8a64358b6e04d26147aabfba30624368 |
| r9a05 | round9_holdout | 652 | 598 | 54 | loss | 1529 | -877 | dc91fdac96cbad0cadb5396fb7221268d7b1711aed858d78acfb7780add0208c |
| r9a06 | round9_holdout | 652 | 655 | -3 | win | 1443 | -791 | 2bcc0c89a3c983ed208d313221978db6ca6df31750fdb86948e53f04b29d6d05 |
| r9a07 | round9_holdout | 848 | 923 | -75 | win | 1573 | -725 | df3e96aac0df9390b78fe1db196f32c83b6998f01be140cd1ea52a58b41e764d |
| r9a08 | round9_holdout | 909 | 922 | -13 | win | 1878 | -969 | 956f6483b0a7a5f817c83b52d90fb974c82d9e504bdf16bba3bbdba3f01fe336 |
| r9a09 | round9_holdout | 752 | 726 | 26 | loss | 1665 | -913 | 97a467593b0f30a06cb3716004967cb7f529e75c6e6da5ac18afaf5187d38dd3 |
| r9a10 | round9_holdout | 792 | 772 | 20 | loss | 1603 | -811 | 9aee8a25781e49c5a7bcf8a742afd7cbb562c3ee4897a6b9e2ffdf21996f06cb |
| r9a11 | round9_holdout | 587 | 798 | -211 | win | 1209 | -622 | 8ecd29b9af1f1d8a37c8afedea9294b8f5708180be845994d8466c56ea774507 |
| r9a12 | round9_holdout | 8669 | 10433 | -1764 | win | 11497 | -2828 | a0a1140aace769dc3bb50327147bbc199c471b96efb6c7bad9dcd73e35cb5360 |
| r9a13 | round9_holdout | 9311 | 8775 | 536 | loss | 17029 | -7718 | 6247cbfa05ae8e320e4dfbf3823d2a4c689065e5f174fa357de8afd42fece870 |
| r9a14 | round9_holdout | 3892 | 4971 | -1079 | win | 7645 | -3753 | 08130f6e7903718eb9d1081eb9cc7473b7ef525a389f70e38f64b6382209357a |
| r9a15 | round9_holdout | 3180 | 4428 | -1248 | win | 6077 | -2897 | 45292031adcb7ccd51ff2b5b6d959699786fcbca6afbd86277201808018fdd39 |
| r9a16 | round9_holdout | 2726 | 4023 | -1297 | win | 4665 | -1939 | 9d92e5c8d149f106d9b7ede97dad7d417241326ed038c172edf6d178302e0736 |
| r9a17 | round9_holdout | 855 | 1186 | -331 | win | 1520 | -665 | 514952da80f6578abc07d49d003608d1165cdb2da23011cb0c80b6741db85675 |
| r9a18 | round9_holdout | 416 | 524 | -108 | win | 836 | -420 | f27863c395075f1d82328a5758dbecd4c549722c386df904dbb075254ab50335 |
| r9a19 | round9_holdout | 1289 | 2098 | -809 | win | 2891 | -1602 | 167dc660fbbaea18a794ccfc9e3f5b213688e9c5f9957b742366e1647cb49e26 |
| r9a20 | round9_holdout | 763534 | 1038315 | -274781 | win | 796363 | -32829 | 10b365deabb4a11a8d706943832f65c4b3a63943528c3379a69dd2ca8274daea |
| r9a21 | round9_holdout | 684070 | 1020501 | -336431 | win | 724925 | -40855 | c914780766a561c79956fd1145f197439d196aa6cc3963540a4a8196786689a0 |
| r9a22 | round9_holdout | 1137325 | 1521217 | -383892 | win | 1174446 | -37121 | afe4419d76c0db3302f14ed6eb3d3e3a73dd7511365151439bc9c5669ae516c4 |
| r9a23 | round9_holdout | 74115 | 106537 | -32422 | win | 85571 | -11456 | a23c65e7f92eeed287965b56eaf14ca4af17d3c86795e9757770f0d2724c3592 |
| r9a24 | round9_holdout | 84650 | 126400 | -41750 | win | 93745 | -9095 | 78f2444a687b7202677c678feee5dbffc5a92510aaa35228dfc41518ebc59742 |
| r9a25 | round9_holdout | 129168 | 201684 | -72516 | win | 206364 | -77196 | 26321fe019dff812208485bbd10b435c089d974290a9edf8d719efc67efda811 |
| r9a26 | round9_holdout | 245895 | 436924 | -191029 | win | 268101 | -22206 | 9dc7cf4fe45b4e16047b4fc67d810eb7afc63d1d6b8fbef9f5acbea39f0feb92 |

注：Δ vs QOY4 = actual − QOY4 实际（负为胜）；Δ vs 旧YUVA9 = actual − 旧 YUVA9 实际（45 项均 ≤0）。SHA 为 v2 完整流（头+载荷+尾）字节的 SHA-256；QOY4/QOY3 上游流 SHA 见 comparison.csv/summary.csv。
