# QOI Next 第八轮验证：RGB 四模式混合与 YUV LEFT/UP 完整单遍码流实测

本轮按用户 `review-rate7` 的优先级执行压缩率专项：**暂缓 AVX2/NEON/CUDA、集成和纯性能扩张**，把第七轮的两列估算落成可真实解码回环的完整码流，并恢复严格单遍、固定内存约束。详细证据见 [rgb8/REPORT.md](../research/qoi-next/rgb8/REPORT.md)、[yuv8/REPORT.md](../research/qoi-next/yuv8/REPORT.md)、[round8-verify/REPORT.md](../research/qoi-next/round8-verify/REPORT.md)、[round8-holdout/REPORT.md](../research/qoi-next/round8-holdout/REPORT.md) 与 [ui-control/REPORT.md](../research/qoi-next/ui-control/REPORT.md)。

## 0. 结论摘要

- **RGB 四模式 `maskUp` 已从估算落成完整码流 `QNRG v1`，估算逐项成立**：review-rate7 主集 **105/105** 实际完整字节等于 `rgb.csv maskUp`（不只是近似；payload bits 也 105/105 相等，合计 4,454,992,051 bit）；对原版 QOI **105 小 / 0 平 / 0 负**，总字节 **556,877,414 B vs 654,652,821 B，−14.9355%**。最差项 `hgame12` 仍小 1.9383%，最大节省 `hphoto05` 3,078,013 B。
- **YUV `GH16+行内RUN+块级LEFT/UP` 已落成完整码流 `YUV8`**：主集 **175/175** 实际完整字节等于 `i420.csv up`；对原版 QOY **169 小 / 0 平 / 6 负**，总字节 **419,488,078 B vs 527,679,088 B，−20.5032%**。剩余六项为 `win07`(+563 B)、`win08`(+7,866 B)、`win09`(+2,532 B)、`win10`(+1,106 B)、`win12`(+1,725 B)、`hphoto01`(+8,519 B)。
- **新独立留出集上两方案均 59/59 全胜，且实际=估算**：round8 留出 59 项/134 条上游流（photo 24、game 16、screen 16、window 3），新候选实际验收 RGB24 59 条与 I420 59 条。RGB **373,124,116 B vs QOI 445,288,855 B（−16.2063%）**，最差余量 `r8game14` 4.6175%；I420 **176,862,032 B vs QOY 217,455,550 B（−18.6675%）**，最差余量 `r8screen11` 4.4166%。此前失败的 screen/window 类此次均全胜。
- **严格单遍与 32 B 固定开销已恢复并过独立审计**：两套格式都把固定开销拆为 **20 B 头 + 12 B 尾**；编码先写头、按行/块只追加、尾部写 `payload_bits` 与 CRC-32，无整图预扫描、无回填。RGB 编码器固定 53,776 B（含 49,152 B 上一行历史 + 4 KiB 输出暂存）；YUV 只保留两条行缓冲与 64 KiB 输出缓冲。主集 280/280 条实际流经独立实现解析、解码、重编码逐字节一致（详见 §4）。
- **尺寸硬约束的判定要分范围说**：**已实测 RGB24 全部样本通过**（主集 105/105 + 新留出 59/59）；**YUV 新留出 59/59 全胜，但主集仍有六条严格更大**，因此不能说 I420 对所有内容无条件通过。全局/全流硬约束若指“任何已见样本都严格小”，目前仍未完全通过；若限定为 RGB24 或“新采集分布上的 I420”，则有完整码流证据。不要再把估算或单轮留出当成全局通过。
- **我的去留建议**：新格式值得继续，但只建议再做一轮有明确阈值的收口：① 针对 I420 六条残余（五个小窗口 + 一张照片）定位并补救，或明确把“小窗口/极小帧”排除出目标 profile；② RGB 可进入规范收口与工程代价评估。**在六条未解释/未补救或未明确排除前，不应开始全局 SIMD/CUDA/产品集成**；P1 的 RGBA/YUVA 真透明对照与独立 auto 留出本轮未完成。

## 1. 先回应第七轮报告的两点审阅意见

1. **失败集不是漏算，是方案不同**：已改写 [qoi-next-validation-7.md](qoi-next-validation-7.md) 与 [qoi-analysis/REPORT.md](../research/qoi-next/qoi-analysis/REPORT.md)。`REVIEW`/此前列出的 8 个内容、16 条布局是 **GH16+run** 的失败集；第七轮最佳 W8/GW8 的失败集是按 `sizes.csv` 全量重算的 **39 条布局流 / 35 个去重内容-布局对**。两者比较对象不同，不应写成“REVIEW 漏列”。
2. **单遍约束偏离已纠正**：第七轮 `qn_rate8.hpp` 的“先遍历算位数、再遍历编码、最后回填 CRC”仅适合作压缩率原型，不符合严格单遍。本轮两个新 codec 都重新实现为流式单遍（见 §3），并用独立审计验证；第七轮报告也补记了该限制。

## 2. 主集 105 RGB24：四模式 QNRG 实测

### 2.1 语法与状态

- 调度单位是完整 **8 个像素**组；CRC-32/ISO-HDLC，逐完整组选最短模式（同长优先 GW8，全同前像素组强制 RUN）：
  - `0` = **GW8**：RGB 做可逆 `(R−G, G, B−G) mod 256`，亮度/行内左预测与 ZigZag 残差，3-bit 位宽码 `{0,2,3,4,5,6,7,8}`。
  - `10` = **长 RUN**：1–256 个完整组与前一像素相同，8-bit 组数减一，不跨行；所有同前像素完整组只走 RUN。
  - `110` = **变化掩码 + QOI 像素码字**：8-bit 掩码标识变化像素，变化者使用 INDEX/DIFF/LUMA/RGB 字节码字，未变化者复制 `prev`；64 槽颜色表按所有模式的还原像素同步更新，`prev` 初始黑、跨行保持。
  - `111` = **COPY_UP**：仅完整组、仅 `y>0` 且 `width*3<=49,152` 时，复制正上方同位置 8 像素（24 B）；历史只保存上一行。
- 行尾不足 8 像素写原始 24 bit/像素短尾；位流连续 LSB-first、跨组跨行不补齐，帧末补零一次。全 105 条实际模式：GW8 43,585,928 组、RUN 10,770,768 组、MASK+QOI 13,097,836 组、COPY_UP 1,874,081 组。

### 2.2 实际字节与胜负

| 方案/口径 | 流数 | 对上游严格小/平/大 | 候选完整字节 | 上游字节 | 总差 | 最差余量 |
|---|---:|---:|---:|---:|---:|---:|
| round6+7 主集 QNRG | 105 | **105 / 0 / 0** | **556,877,414** | 654,652,821 | **−97,775,407 B（−14.9355%）** | hgame12 1.9383% |
| round8 新留出 QNRG | 59 | **59 / 0 / 0** | **373,124,116** | 445,288,855 | **−72,164,739 B（−16.2063%）** | r8game14 4.6175% |

主集分类（均为实际字节）：win 16/16（−22.0314%）、game 16/16（−9.7606%）、photo 16/16（−17.2664%）、hwin 1/1（−22.8488%）、hscreen 16/16（−16.6217%）、hgame 16/16（−8.9228%，最差 hgame12）、hphoto 24/24（−17.3024%）。新留出：window 3/3（−23.4981%）、screen 16/16（−14.2475%）、game 16/16（−9.9364%）、photo 24/24（−19.0166%）。

实测确认：encode→decode byte-exact **105/105**、留出 **59/59**；编解码模式统计/位计数一致 105/105、59/59；官方主集码流 105 个已物化并 SHA-256 校验；留出由 `round8-holdout` 独立用 `rgb8_cli` 重跑 roundtrip，**59/59** 无损、独立解码 raw SHA-256 **59/59** 匹配、与官方 CSV 的字节/位数/CRC/SHA 逐项一致（`actual_reconcile_summary.json` mismatches=[]）。

## 3. 主集 175 I420：GH16 + 块级 LEFT/UP 实测

### 3.1 语法

- Y、U、V 三平面各自按行，完整 **16 样本块**；定宽 8 档 `{0,2,3,4,5,6,7,8}` 与 Rice k=0…6 取短者；tag 15 扩展：后接 `0` 为行内连续零残差 RUN（8-bit 计数、第 13 bit 后的段长规则），后接 `1` 为 **UP**。
- 非零完整块比较 LEFT 与 UP 的实际码长，仅 `y>0 && H_U+5 < H_L` 时用 UP；UP 的 5-bit 前缀后写相对上一行同位置重算的标准 GH16 块；首行只能 LEFT；短尾写原始 8 bit/样本。
- 不实现 `span` 跨行零块合并，也没有 `copy` 快捷路径；因此这里的实际 `up` 是用户 `i420.csv up` 列精确目标。

### 3.2 实际字节、失败项与留出

| 方案/口径 | 流数 | 对上游严格小/平/大 | 候选完整字节 | 上游字节 | 总差 | 最差余量 |
|---|---:|---:|---:|---:|---:|---:|
| round6+7 主集 YUV8 | 175 | **169 / 0 / 6** | **419,488,078** | 527,679,088 | **−108,191,010 B（−20.5032%）** | 最差仍为失败项 |
| round8 新留出 YUV8 | 59 | **59 / 0 / 0** | **176,862,032** | 217,455,550 | **−40,593,518 B（−18.6675%）** | r8screen11 4.4166% |

主集六条失败（均为实际码流，超差额与估算一致）：

| id | 上游 QOY 字节 | YUV8 字节 | 超出字节 | 超出比例 |
|---|---:|---:|---:|---:|
| win07 | 146,026 | 146,589 | +563 | 0.386% |
| win10 | 106,113 | 107,219 | +1,106 | 1.042% |
| win12 | 109,442 | 111,167 | +1,725 | 1.576% |
| win09 | 77,348 | 79,880 | +2,532 | 3.274% |
| win08 | 51,024 | 58,890 | +7,866 | 15.416% |
| hphoto01 | 74,142 | 82,661 | +8,519 | 11.490% |

主集 `up` 全部 175 条实际 payload bits 与独立复刻 `i420.ps1` 的位长相等（不只是取整后字节相等；总 32 B 固定开销头+尾）。分类实际：auto I420 **70/70**（−23.1374%）；原窗口 11/16（−18.5940%）；新桌面截图 16/16（−19.6770%）；原游戏 16/16（−25.0758%）；新游戏 16/16（−25.6083%）；原照片 16/16（−14.9531%）；新照片 23/24（−15.1540%）；新窗口 1/1（−23.3778%）。

新留出分类实际：window 3/3（−19.7694%）、screen 16/16（−16.2283%）、game 16/16（−26.3145%）、photo 24/24（−16.1350%）。roundtrip **175/175**、留出 **59/59** 逐字节一致；留出 59 条由 `round8-holdout` 独立用 `yuv8_tool` 解码，raw SHA-256 **59/59** 匹配，官方 CSV 与我方逐项一致。

### 3.3 模式与复杂度观察（只作方向性）

175 条共 81,317,906 个完整 16 样本块：LEFT 45,272,211（定宽 4,562,972、Rice 40,709,239）、UP 21,540,385（定宽 6,935,912、Rice 14,604,473），Rice 合计 55,313,712 块（68.02%）；行内零残差块 14,505,310。编码/解码速度仅未优化标量基线（CPU2，编码约 24.80 MB/s、解码 44.99 MB/s，含夹具开销），**不作性能结论**。RGB 标量参考约 66.76 MB/s 编码、83.94 MB/s 解码（CPU1，内存内单次）。本轮没有 SIMD/多线程/CUDA。

> **第九轮固定内存复核**：第八轮此处/摘要将对内存的表述与实测混在一起。第九轮 `container9` 实测确认 YUV8 编码器每次有 3 次动态分配，共 65,536+2w B、解码 2w B（随宽度变化），只有 RGB8 编码器是固定 53,776 B 且堆0。原计划“固定内存、历史与宽度无关”在 YUV 上**未恢复**；第九轮建议调用方提供显式workspace并修订字面约束，详见 [第九轮报告](qoi-next-validation-9.md) §3.2。

## 4. 严格单遍、有界工作内存、无回填与独立复核

### 4.1 头尾结构与实现约束

- **QNRG v1**：20 B 头（magic/version/layout/flags/header_bytes/width/height/header CRC）+ 连续载荷 + 12 B 尾（`payload_bits` u64 + payload CRC-32）；完整字节恒为 `20 + ceil(bits/8) + 12 = 32 + ceil(bits/8)`。`Encoder::begin` 只写头；`push_row` 逐行读取、组内只读本行，处理完才把当前行存入 49,152 B 历史；`finish` 结束 pending RUN 并写尾，CRC 增量累计。`sizeof(Encoder)=53,776 B`，无整图缓冲；调用者行缓冲可立即复用（已有毒化测试）。
- **YUV8**：20 B 头（`QNY8`、版本、布局、flags/reserved、宽、高、`raw_size`）+ 位流 + 12 B 尾（`payload_bits`、`total_bytes`、CRC-32 覆盖前序全部字节）。只通过 `RowSource` 顺序取行，每行 Y/U/V 各读一次，只留两条 `w` 字节行缓冲与 64 KiB 输出暂存；先写头、结束后写尾，只追加不回填。解码端自校验截断/尾随/CRC/头字段/位长/补零/非法 tag/首行 UP/跨行 RUN/Rice 越界等。
- 对第七轮问题的回答：**新原型没有整图预扫描、没有回填、最终长度与 CRC 都在帧尾**；旧 `rate8` 原型未被修改为新产品，只补记局限。

### 4.2 独立复核（`round8-verify`）

- 独立 C++ 估算器按 `review-rate7` 文字规则重写，不调用用户 PS1：RGB `maskUp` **105/105** 与 `rgb.csv` 相等、105/105 严格胜（总比−14.9355%）；I420 `up` **175/175** 与 `i420.csv` 相等（`gh16/run/copy/spanBits/span` 也全等）、169/175 胜（总比−20.5032%）。估算汇总见 [round8-verify/estimate_summary.json](../research/qoi-next/round8-verify/estimate_summary.json)。
- **独立实际码流复核**：从零实现的独立解析/解码/重编码器直接读取 codec 导出文件，**RGB 105/105、I420 175/175** 全部通过 header/container/raw_equal/reencode_equal；每流实际字节=独立期望、固定开销恰好 32 B、尾部声明 payload_bits 与独立重编码一致。由 raw 重生成的 280 条码流与导出文件 SHA-256 **280/280 相等**；实际字节、payload_bits 与 codec CSV 逐流 mismatch=0。模式计数与 codec 汇总逐项相等（RGB 69,328,613 组；I420 81,317,906 块），COPY_UP 预算边界 w=16384 允许 2048 组 / w=16385 禁用、首行 UP 拒绝均验证通过。见 [stream_verify_summary.json](../research/qoi-next/round8-verify/stream_verify_summary.json)、[stream_verify_exported_summary.json](../research/qoi-next/round8-verify/stream_verify_exported_summary.json) 与 [round8-verify/REPORT.md](../research/qoi-next/round8-verify/REPORT.md)。
- **独立单遍/内存审计**：RGB 105 条共 **198,043 行**逐行送入 `push_row`，**123,092 次**已输出前缀校验 0 失败、编码期间堆分配 **0 B**（`sizeof(Encoder)=53,776 B`）；I420 175 条共 **636,109 行**按 Y→U→V 每行一次，**6,668 次**前缀校验 0 失败、编码期间 3 次分配恒为 **65,536+2w B**（最大 80,818 B）；Observer 确认头→逐行读出/编码→尾的事件顺序，未发现预扫描、整图第二遍或已写字节回填。
- **负向与 codec 自测**：独立 verifier 负测试 **1415/1415**（RGB638/YUV777：截断、位翻转、CRC/头CRC、尾随、补零、位长、COPY_UP 首行/超预算、首行 UP、非法嵌套 tag、RUN 越行、Rice 越界、非法 QOI 码字等）；codec 自身测试 RGB `rgb8_test` **3105 checks / 0 failures**（`-O2` 与 ASan+UBSan 两遍，含 320 fuzz）；YUV 边界 **917/917**、负向 **5664/5664**、175/175 trace。独立审计未重跑 codec 全部自测条数；范围与未确认项以 [round8-verify/REPORT.md](../research/qoi-next/round8-verify/REPORT.md) §4 为准。

## 5. round8 新独立留出集：两方案 59/59，但独立性与覆盖有边界

- 数据：**59 项 / 134 条上游布局流**（photo 24、game 16、screen 16、window 3；RGB24 59、I420 59、NV12 仅 game 16）。387,102,382 像素，raw 1,893,232,964 B，全部只在 ignored `bin/qoi-next-research/data/round8/`。59 个源文件 SHA、134 条 raw SHA 与 round6+7 交集均为 0，路径交集 0，集内 raw 两两不同；`validation.json` issues=[]。
- **来源级独立性有限**：52/59 项仍来自 round6/7 已采样的同一批文件夹（photo 20、game 16、screen 16），仅 7/59 为全新文件夹（自拍照片 4 + 新 CUA 窗口 3）。所以是“文件级新留出”，不是完全独立的新设备/新场景。**无独立 auto**：本机只有 round6 已用的 70 帧，不能声称 auto 泛化。本轮新 CUA 抓 4 张，其中 1 张与 round6 win06 SHA 相同已剔除，纳入 3 张（HYP、QQ、Code-Insiders）；另有 3 个应用审批超时未抓。
- 上游基线（真实原版 QOI/QOY，134/134 往返成功）：QOI RGB24 59 条 445,288,855 B（9.202503 bpp）；QOY I420 59 条 217,455,550 B（4.494016 bpp）；QOY NV12 16 条 53,153,435 B（与同项 I420 等长，不重复计）。新 codec 只实现 RGB24 与 I420，所以候选实际验收为 118 条，NV12 16 条未做新格式编解码。
- 估算器对 review-rate7 的 RGB 105 行×25 列、I420 175 行×6 列逐位一致；round8 的 RGB 估算 ref 与实际上游 59/59 相等；两方案实际=估算都是 **59/59**（位长相等），且逐族全部全胜（见 §0/§2/§3）。
- alpha 口径：30 项源图带 alpha，其中 3 项 alpha 变化（r8game09、r8game11、r8win00，共 8 条流）按背景扁平化，**仅为诊断，不是 RGBA/YUVA 无损**。

## 6. UI 受控实验：开关能解释 near 比例，但不是唯一因果

为回应用户“模糊、阴影、抗锯齿可能影响”的假设，新建 3 个确定性合成 UI 布局（设置/聊天/中文仪表盘），1280×800，全因子：字体 AA（bin/gray/ss4）× 模糊（0/0.8px）× 阴影（无/有）× 背景（纯色/半透明合成壁纸）= **72 项 RGB24 + 72 项 I420**。数据只在 ignored `bin/qoi-next-research/data/round8/ui_control/`；上游 QOI/QOY 为真实字节且 144/144 往返，候选为 review-rate7 规则**估算**（不是 codec 实测）。

| 方案（合成 72 项） | 总字节 vs 上游 | 严格胜出 | 说明 |
|---|---:|---:|---|
| GW8（RGB24） | 39,106,495 vs QOI 20,898,125（+87.13%） | 0/72 | 纯块格式在 clean UI 最差，最差 +735.4% |
| GW8+长RUN | +64.76% | 0/72 | 只延长 RUN 不够 |
| 变化掩码含 INDEX（无 COPY_UP） | 20,688,397（−1.00%） | 45/72 | 布局 C 仍反向 +1.76% |
| **maskUp（RGB 四模式）** | 16,264,270（**−22.17%**） | **72/72** | 单点节省 7.67%…64.13%，全部合成 UI 胜出 |
| GH16（I420） | 18,533,991 vs QOY 14,069,632（+31.73%） | 9/72 | 仅 GH16 不足 |
| GH16+行内 RUN | 17,294,154（+22.92%） | 12/72 | |
| GH16+COPY（仅上一行同组） | 11,484,576（−18.36%） | 66/72 | |
| **GH16+LEFT/UP（YUV8 对应估算）** | 10,632,394（**−24.43%**） | **66/72** | 仍 6 条失败；span 另为 −26.59%、67/72 |

- **受控配对效应（near = 不为前一像素且三通道绝对变化均 ≤3 的像素占比）**：全 72 项 near 0.0555%…20.1966%，eq 72.3%…97.8%。配对均值变化：flat→acrylic 底图/透明合成 **+12.85 个百分点**，无→有阴影 **+4.64 pp**，blur 0→0.8px **+1.37 pp**，AA bin→gray **+0.07 pp**、gray→ss4 **+0.03 pp**。因子主效应样本内 R²≈0.991，但贡献顺序为 backdrop≫shadow>blur>layout≫AA。
- **near 不是唯一解释**：AA bin→gray 在 clean flat 几乎不改变 near（+0.09 pp），却令 QOI bpp 从 0.434 升到 0.771、maskUp 相对优势从 −34.4% 缩到 −18.2%（RAW 字节占比 1.5%→42.5%，RUN 53.8%→26.0%）；阴影增加 near 反而让四模式块更优（−12.2 pp），acrylic 更增加 near 却让块优势缩小（+22.1 pp）。16 对同布局、near 几乎相同（差≤0.6 pp）的样本，maskUp 余量差可≥8 pp（最大 21 pp）。near 与 maskUp 余量的 Pearson 全样本 +0.539，但 flat 子集 −0.778、acrylic 子集 −0.615（方向翻转）；near-only 线性 R² 仅 0.29。更贴近机制的是“精确重复段长度 + 局部状态变化”。
- **结论**：模糊/阴影/字体 AA/透明合成确实能显著改变 UI 的重复与微小变化比例，也能使纯 GW8 的损失大幅变化；但它们不是唯一决定因素，且四模式 maskUp 在所有 72 项仍全胜。YUV 的 LEFT/UP 在 6 个最 clean 的合成 UI 上估算仍略输 QOY，提醒 YUV 仍有小 UI 残余问题。以上是合成、单分辨率、单主题、样本内描述，**不能当作真实 UI 胜率或 alpha 结论**，也未验证 codec 单遍/内存。

## 7. 局限、未完成与下一轮建议

**未完成/未覆盖（如实记录）**：

- P1 RGBA32/YUVA420P 真四通道对照未做；round8 的 RGB/I420 码流与 UI 实验都不含 alpha 无损；alpha_varying 仍只是扁平化诊断。
- P1 新独立 auto 片段未获得；round8 无 auto，无法验证 auto 70/70 的样本外泛化。window 仅 3 项，source 级别独立性有限。
- P2 完整 LZ4 式任意起点/可变长度匹配、SIMD、CUDA、性能优化与产品集成未做；本轮只有标量参考和单次方向性计时。
- YUV 六条主集残余仍存在（虽然新留出全胜）。任何“新格式全面优于上游”的表述都不成立。
- YUV 的文件级峰值内存未单独测量；独立审计用全局 new 计数与源码推导（非 OS RSS）：RGB 编码 0 B 堆分配、YUV 编码恒为 65,536+2w B；RGB 解码 API 需调用方提供整幅 raw 输出缓冲（内部状态固定，不是输出常量内存），YUV 解码有逐行 ByteSink。大规模吞吐/延迟未评估。
- 从零独立解析/重编码/负测试只覆盖主集 280 条（RGB 105 + I420 175）；round8 新留出 59+59 由 `round8-holdout` 用 codec CLI 独立重跑往返/解码、SHA-256 与官方 CSV 对账（59/59 各布局），未再跑第二套从零解析器；NV12、alpha、其他平台/编译器不在独立实测范围。

**建议（去留）**：

1. **保留并推进 RGB QNRG 四模式路线**：105/105 主集与 59/59 新留出全胜且实际=估算、单遍固定内存已通过；其中变化掩码+INDEX、长 RUN、COPY_UP 都是必要组合（单加 RUN 在 UI 反降胜负、仅掩码仍在部分 UI 输）。下一步可做规范冻结、跨平台参考实现与（若尺寸门槛明确通过后）SIMD/吞吐立项；但若全局硬约束要求所有布局统一格式都全胜，仍应先解决 YUV 残余并补齐 alpha。
2. **YUV LEFT/UP 值得继续但需一轮小范围收口**：主要收益来自逐块 UP 和行内 RUN，GH16 单独不够；新留出 59/59 是强信号，但主集六个小窗口/一张照片失败，说明“小帧+纯色/细文字”仍可能被 QOY 的轻量逐像素 RUN/INDEX 机制击败。建议对六条做逐块码长分解（UP/RUN/Rice 前缀开销、与 QOY 的运行/索引差距），尝试小幅降低小帧固定开销或增加轻量逐像素回退；若下一轮仍不能全胜，则按用户约定明确停止扩展新 YUV 格式，或把目标 profile 限定为“不含极小窗口 UI”，不应偷偷外推。
3. **在尺寸门槛未完成前，保持 P2 暂缓**：不建议立即做全局 AVX2/NEON/CUDA/集成；RGB 可作为已过验证的候选进入工程评估，YUV 先收口。
4. **P1 补数据**：若继续，需用户/环境提供新的独立 auto 片段与更多新窗口；RGBA/YUVA 四通道应单独设计、实际编解码并计入完整头尾，不得拿扁平化诊断替代。

## 8. 产物索引与复现

| 工作流 | 报告/关键证据 | 实际产物 |
|---|---|---|
| RGB codec | [rgb8/REPORT.md](../research/qoi-next/rgb8/REPORT.md)、[FORMAT.md](../research/qoi-next/rgb8/FORMAT.md)、[results/rgb8_streams.csv](../research/qoi-next/rgb8/results/rgb8_streams.csv)、[round8_holdout_tables.md](../research/qoi-next/rgb8/results/round8_holdout_tables.md) | `research/qoi-next/rgb8/` 源码/测试；ignored `bin/qoi-next-research/build-rgb8/streams_rgb24/` 105 流 |
| YUV codec | [yuv8/REPORT.md](../research/qoi-next/yuv8/REPORT.md)、[FORMAT.md](../research/qoi-next/yuv8/FORMAT.md)、[results/main_summary.json](../research/qoi-next/yuv8/results/main_summary.json)、[results/round8_summary.json](../research/qoi-next/yuv8/results/round8_summary.json) | `research/qoi-next/yuv8/src/`；ignored `bin/qoi-next-research/build-yuv8/streams/{main,round8}/` |
| 独立复核 | [round8-verify/REPORT.md](../research/qoi-next/round8-verify/REPORT.md)、`estimate_*.csv`、`stream_verify*.json/csv`、独立审计 CSV | 独立 C++ 估算/解析/编码器；不复用 codec 源码 |
| 新留出 | [round8-holdout/REPORT.md](../research/qoi-next/round8-holdout/REPORT.md)、`dataset_items.csv`、`upstream_baseline.csv`、`estimate_summary.json`、`actual_rgb8.csv`、`actual_yuv8.csv`、`actual_reconcile_summary.json` | raw 只在 ignored `bin/qoi-next-research/data/round8/` |
| UI 受控 | [ui-control/REPORT.md](../research/qoi-next/ui-control/REPORT.md)、`results/headline.json`、`factor_summary.csv`、`near_effects.csv`、`matched_near_pairs.csv` | PNG/raw 只在 ignored `bin/qoi-next-research/data/round8/ui_control/` |

复现入口（WSL，工作树根目录）：`bash research/qoi-next/rgb8/run_all.sh`、`bash research/qoi-next/yuv8/run_all.sh`；独立复核、留出与 UI 见各自 REPORT 的复跑命令。重数据只留在 ignored bin；本轮结束清理构建物/日志/草稿并仅 git add 暂存，**不执行 git commit**。

前序报告：[第一轮](qoi-next-evaluation.md)、[第二轮](qoi-next-validation-2.md)、[第三轮](qoi-next-validation-3.md)、[第四轮](qoi-next-validation-4.md)、[第五轮](qoi-next-validation-5.md)、[第六轮](qoi-next-validation-6.md)、[第七轮](qoi-next-validation-7.md)。
