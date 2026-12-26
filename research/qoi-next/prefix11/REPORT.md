# prefix11 报告：相等前缀延迟提交、ROW RUN 延迟提交与固定历史原型实测

任务 task-58（树 tree-63731d7c648bbd7a，分支 feat-qoi-next）。基线：用户已提交第十轮 17a3a38；工作树干净开始，旧目录只读未改。实现/测试/文档只在 research/qoi-next/prefix11/，原始流、编译物与 dumped 流只在 ignored bin/qoi-next-research/build-prefix11/。**不含性能、吞吐、RSS、SIMD、CUDA 结论**（没有测量）。

回归范围：YUV9 flags7 320 条（306 主集+14 视频）、旧 45 透明图、第十轮新 74 图都是**已见设计/回归集，不是新留出**；没有泛化宣称。YUVA11 的 119 条 0x15 实际流是 yuva11 本轮落盘，只读逐字节/SHA 对照（非新留出）。旧 build 的 YUVA10 实际流/旧 QNC2 0x0D 实际流未保留，参考由只读旧编码器从旧 raw 重建（见 §8 范围）；YUVA11 实际流在 ignored build-yuva11/streams。

## 1. 结论（先列实际结果）

1. **基线 flags7 COPY_ROW 延迟提交两变体都实现并逐字节验证**：变体 A 历史重建（无前缀 stage，多内部历史回读）与变体 B 有界前缀 stage（stage 4,608 B 容量；实测触及 4,607 B）。合成边界 8,778/8,778、自测 2,075/2,075、真实 YUV9 flags7 320×2=640 行与 YUVA10 flags7 119×2=238 行全字节等价、解码回环且外部读=raw。两种变体真实全量统计（rows/copied/coded/位数）一致。
2. **ROW RUN 单独实现、单独验证**：QNC2 0x0D（旧 ROW RUN）119 项×2 变体=238 行全字节等价；yuva11 暂定 0x15（ROW RUN+gap8）119 项×2=238 行既与 yuva11 参考编码逐字节相等，也与 yuva11 实际流 SHA 119/119 相同。常量优先/重复/普通三态、pending run、历史保护与结尾 CONST 优先均有针对性边界与真实流覆盖（§3.3、§6）。**没有用基线结论替代 ROW RUN 验证。**
3. **w=65536 对抗峰值（实测）**：变体 B 前缀 stage 触及 **4,607 B / 36,855 bit**（理论裸载荷上界 4,608 B=4096×9/8；最后完整块若仍全等则整行 COPY/REPEAT/CONST，该块无需暂存，省 1 B）。同时 stage+当前组16 B+差异样本1 B = **4,623 B**；另 stage 位累加器+计数 12 B → **4,635 B = 4.526 KiB**。比裸 4,608 B 多 27 B（固定小状态，不是隐藏历史）。容量仍取 4,608 B。对象 sizeof(DeferredRowEncoder)=536 B、可选输出 bit 暂存 65,536 B、固定历史 65,536 B **另列**（§4），不称总内存 4.5 KiB。
4. **严格外部单读**：全部 12,438 个有效编码运行（自测非负 2,068 + 边界 8,778 + 真实矩阵 640+952）的 externalReads == raw_bytes；ROW RUN 两变体同样满足。外部读之外的内部历史回读分开计数（§5）：变体 A 在真实 YUV9 320 baseline 比 B 多 53,048,654 次历史 load（replay 54,065,428，above 少 1,016,774），在 YUVA flags7 119 多 21,969,982，在 ROW RUN 119 多 22,208,001；变体 B 的 histReplayLoads=0。外部读没有增加。
5. **0x15 结果**：与 yuva11 实际 119 条全字节相同（gap8_actual_sha.csv 119 match/119；我们的 dumped 流在 build-prefix11/streams/yuva/qnc2gap8/）。旧 45 合计：flags7 14,344,293、0x05 14,343,413、0x0D 14,340,714（与第 10 轮公布合计一致）、0x15 14,249,964；全 119 的 0x15 合计 21,851,087（与 yuva11/rate.csv 目标一致）。0x15 是 yuva11 的暂定新 profile，尚未冻结；本轮只对照，不代替其规范验证。
6. summary.json 57 项检查全 PASS。所有旧目录未改；没有 stage/commit。

## 2. 实现与测试口径

- 源码：src/prefix11_codec.hpp（独立原型，include 只读 mem10 的底层 BitWriter/GH/Crc 工具；自带延迟提交状态机与 QNC2 core）；src/prefix11_tool.cpp（自测/边界/真实矩阵，参考编码器只读调用 yuv9、qna9v2、yuva11/qn_yuva11 的编码与解码）。tests/{run_all.sh,merge_csv.py,aggregate.py,summarize.py,sizeof_probe.cpp}。
- Profile：Yuv9Flags7、Yuva10Flags7、Qnc2Base(0x05)、Qnc2RowRun(0x0D)、Qnc2Gap8(0x15)。每个 (item,profile) 都测 staged=false（A，hist 列）与 staged=true（B，stage 列）。详见 DESIGN.md / FORMAT.md。
- 所有字节等价判定是完整流比较（不是只比 payload）：flags7 对只读参考编码器；QNC2 对 yuva11 的 encodeYuva syntax=0/1/2（兼容 0x05/0x0D/0x15）。解码回环：flags7 用 mem10::decodeWhole；QNC2 用 yuva11::decode（支持三 profile）；输出 raw 必须逐字节等于输入。0x15 另外要求我们的 hist/stage 流与 yuva11 实际 119 条文件逐字节相等（SHA 在 §3.3）。
- 边界/自测的外部读计数与解码成功均进 all_ok；负向 7 个行单独计入 selftest。CSV 列为实际测量值，非估算。

## 3. 实测结果

### 3.1 自测（results/selftest.csv）

**2,075/2,075 all_ok = 1**（2,068 有效编码 + 7 负向）。覆盖：
- 小尺寸：w∈{1,2,15,16,17,37,255}，h∈{1,2,3,5}，7 种图案（mixed、eq_alt、diff_last、all_diff、const_diff、rowrun_mix、almost_const_repeat），全部 5 个 Profile × 2 变体。
- **w=65536,h=2 对抗**：Yuv9Flags7、Yuva10Flags7、Qnc2RowRun、Qnc2Gap8 × 9 种图案 eq_alt/diff_first/diff_second/diff_mid/diff_last/all_diff/const_diff/const_tail_alternate/almost_const_repeat × 2 变体（§4.1）。
- tall：Qnc2RowRun/Qnc2Gap8 的 (w,h)∈{(1,65536),(2,65536),(256,256)} × {flat255,const_same,eq_alt} × 2 变体，覆盖 CONST_RUN gamma count=65536（k=16）与长 REPEAT/const 边界；全部通过。
- 负向 7 项：history 容量不足、prefixStage 少 1B（4607）、outBuf 空但 cap>0、行长度错、未送完行 finish、w=65537、CRC 翻转被解码拒绝——全按预期。

### 3.2 合成边界（results/boundary.csv）

**8,778/8,778 all_ok=1**。Profile/图案：Yuva10Flags7（基线 COPY_ROW，9 种 baseline 图案）、Qnc2RowRun（12 种 ROW RUN 图案）、Qnc2Gap8（同 12 种 ROW RUN+gap8 图案）。宽度 36 个：{1,2,3,4,7,8,15,16,17,31,32,33,63,64,65,127,128,129,255,256,257,511,512,513,1024,2047,4095,4096,4097,8191,8192,16383,32767,32768,65535,65536}；高度 1/2/3（w≤1024 另加 5）；两变体。图案包含 equal-prefix 全等/首差位置、常量相同/不同/重复、常值前缀几乎整行、rowrun_mix（constant/REPEAT/CODED 混合切换）。
全部字节等价参考+解码回环+external==raw；实测最大 stage 4,607 B（36,855 bit）、group 16 B、stage+group+held 4,623 B；42 行达到 stage 4,607 B 峰值。YUV9 未做同宽度 sweep；w=65536 YUV9 峰值在自测中（与 YUVA10 同值）。

### 3.3 真实流

#### YUV9 flags7 320 项（results/matrix_yuv9.csv）

| 项目 | hist 变体 | stage 变体 |
|---|---:|---:|
| 项数 / 行 | 320 / 640 行 | 同 |
| all_ok 行 | 320/320 | 320/320 |
| 参考流合计（与发布 tailTagRow 对账） | 618,928,187 B | 同 |
| 其中 306 主集 / 14 视频 | 600,720,356 / 18,207,831 B | 同 |
| raw 合计 | 2,078,679,780 B | 同 |
| 行数 / 复制行 / coded | 1,047,336 / 29,602 / 1,017,734 | 同 |
| external_reads 合计 | 2,078,679,780 B=raw | 同 |
| hist compare / replay / above / total | 86,472,455 / 54,065,428 / 1,990,707,382 / 2,131,245,265 | 86,472,455 / 0 / 1,991,724,156 / 2,078,196,611 |
| hist stores | 1,993,224,099 | 1,993,224,099 |
| 真实流水 stage max（bytes/bit）/group/data 同时峰值 | 0 | 229 B / 1,826 bit / 16 B / 245 B |
| 字节等价+统计一致+解码 | 全 320 | 全 320 |

参考由只读 yuv9::encodeI420(flags=7) 重建，逐项大小==发布 tailTagRow；320 条 hist 变体流已 dump 到 build-prefix11/streams/yuv9/（320 个文件；所有 dump 流的 SHA-256 在 results/streams_sha256.csv）。

#### YUVA10 系列 119 项（旧45+新74；results/matrix_yuva10.csv）

**全部 952 行 all_ok=1**：119 项 × 4 Profile × 2 变体。raw 合计均 187,906,340 B/变体；行数 206,182。

| Profile | old45 参考合计 B | all119 参考合计 B | 行分类统计（hist=stage 一致） |
|---|---:|---:|---|
| Yuva10Flags7（QNA9 v2） | 14,344,293 | 22,333,567 | rows 206,182；coded 164,313；copied 41,869 |
| QNC2 0x05（无 ROW RUN 基线） | 14,343,413 | 22,331,220 | 同上（copied 41,869） |
| QNC2 0x0D（ROW RUN） | 14,340,714 | 22,324,999 | rows 206,182；coded 163,511；const_rows 36,641；repeat_run_rows 6,030；CONST tokens 802；REPEAT tokens 743 |
| QNC2 0x15（ROW RUN+gap8，暂定） | 14,249,964 | 21,851,087 | 同 0x0D：coded 163,511；const_rows 36,641；repeat 6,030；tokens 802/743 |

- 旧45 flags7 合计 14,344,293 与 review-rate9/yuva10 公布一致；0x05 14,343,413 与 container10 公布一致；0x0D 14,340,714 与 container10 公布一致；0x15 21,851,087 与 rate.csv all_gap8 / yuva11 实测一致。这四项都从旧/新 raw 重建参考后测得。
- 0x15 实际流比对：yuva11 的 bin/qoi-next-research/build-yuva11/streams/ 119 个 .qnc2 与我们的 119 个 dumped hist 流（build-prefix11/streams/yuva/qnc2gap8/*.qnc2.bin）SHA-256 全部相同（results/gap8_actual_sha.csv：119 行 match，bytes 与 sha256_actual 列）；同时 matrix 的 all_ok 还要求与 yuva11 encodeYuva syntax2 参考逐字节相同与解码回环。0x05/0x0D 真实流由同一 yuva11 兼容编码器 syntax0/1 生成；没有旧 build 的 0x0D 实际流可直接比对，但有 published totals 对账。
- 旧45 vs 新74 分开（0x0D/0x15 同分类）：old45 rows 88,942 / coded 68,207 / const 18,098 / repeat 2,637 / tokens C314,R400；new74 rows 117,240 / coded 95,304 / const 18,543 / repeat 3,393 / tokens C488,R343。基线 flags7：old45 copied 20,421/coded 68,521；new74 copied 21,448/coded 95,792。未按文件挑选/删除失败样本。
- 真实流 stage 最大实测：bytes 48 B、bits 383、group 16 B、stage+group+held 64 B（全部 profile/119 项）；history variant stage=0。**真实流峰值远低于对抗上界，不能把 4,607 当典型真实值。**
- YUVA10 flags7 / 0x05 / 0x0D / 0x15 的 hist 与 stage 两变体行数/coded/copied/const/repeat/token/rowFlagBits/external/payloadBits/ref_bytes 全一致（汇总脚本逐项比较 0 差异）；0x0D 与 0x15 的 payloadBits 完全相同（gap8 只改块编码，行级分类相同）。

## 4. 内存与峰值（实测 vs 理论分列）

### 4.1 w=65536,h=2 对抗（selftest，stage 变体；表为 Yuva10Flags7 flags7 基线）

| 图案 | eq_alt | diff_first | diff_second | diff_mid | diff_last | all_diff | const_diff | almost_const_repeat |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| stage bytes | 4,607 | 0 | 0 | 2,304 | 4,607 | 0 | 0 | 2 |
| stage bits | 36,855 | 0 | 0 | 18,432 | 36,855 | 0 | 0 | 9 |
| group bytes | 16 | 0 | 1 | 16 | 16 | 0 | 0 | 16 |
| held sample | 0 | 1 | 1 | 1 | 1 | 1 | 1 | 0 |
| stage+group+held | 4,623 | 1 | 2 | 2,319 | 4,623 | 1 | 1 | 18 |
| hist compare loads（两变体同） | 131,072 | 2 | 4 | 65,538 | 131,072 | 2 | 2 | 131,072 |
| hist above loads（stage 变体） | 0 | 131,072 | 131,070 | 65,536 | 2 | 131,072 | 131,072 | 0 |
| external reads / raw | 327,680/327,680（全部） | | | | | | | |

- 上表是 Yuva10Flags7 flags7 基线的 stage 变体。eq_alt/almost_const_repeat 整行相等（第 2 行后 COPY_ROW；YUVA10 有 2 个宽平面 y=1，故 copiedRows=2）；diff_last 是前 4095 个完整块相等、最后样本不同；diff_first/second/mid/all_diff 的相等前缀长度相应为 0/1/32768/0 个样本。所有变体的流与参考逐字节相同，解码回环通过；const_diff 在 flags7 基线走 CODED（首样本即差）。
- **ROW RUN（QNC2 0x0D/0x15）在相同 w=65536 对抗的最大 stage 同为 4,607 B、group≤16、held≤1、data≤4,623**（完整表在 selftest.csv）。与基线的差异符合三态：0x0D diff_first/second/mid/last 的 stage 峰值分别仍为 0/0/2304/4607 B，但首差位置可能要到 isConst 第二排除（如 diff_first group=1,data=2）；const_diff 的 stage=4 B/31 bit（0x15 为 28 bit）、group=16、held=0、data=20、hist_compare=2、hist_above=32、const_rows=6；const_tail_alternate stage=4 B/31 bit、group16、held1、data20、hist_above=64；almost_const_repeat stage=4 B/31 bit、group16、held1、data20、repeat_rows=2。它们都匹配参考逐字节。
- **YUV9 flags7、Qnc2Base、Yuva10Flags7、Qnc2RowRun、Qnc2Gap8 的 w=65536 表在 selftest.csv；最大 stage 同为 4,607 B，group≤16，held≤1，data≤4,623**。0x15 的 const_diff/const_tail_alt/almost_const 的 stage bits 为 28（比 0x0D 的 31 少 3，因 gap8 改变了推测 block0 的位长），也全部匹配参考。
- 变体 A（hist）在同样的 w=65536 对抗中 stage=0；例：Yuva10Flags7 diff_last hist compare 131,072、replay 131,070、above 2、total 262,144；eq_alt compare 131,072、replay 0、above 0（整行 COPY，不重放）。YUV9 eq_alt hist total 65,536；diff_last compare 65,536/replay 65,535/total 131,071。宽=65536 的外读都恰为 raw（YUV9 196,608；YUVA10 327,680）。

### 4.2 真实流峰值/统计（实测）

| 集合 | 项/变体 | stage bytes max | stage bits max | group max | stage+group+held max |
|---|---:|---:|---:|---:|---:|
| YUV9 flags7 320（baseline） | 320×2 | 229 | 1,826 | 16 | 245 |
| YUVA10 flags7 119（baseline） | 119×2 | 48 | 383 | 16 | 64 |
| QNC2 0x05 119（baseline） | 119×2 | 48 | 383 | 16 | 64 |
| QNC2 0x0D 119（ROW RUN） | 119×2 | 48 | 383 | 16 | 64 |
| QNC2 0x15 119（ROW RUN+gap8） | 119×2 | 48 | 383 | 16 | 64 |

### 4.3 缓冲分列（w=65536，实测 sizeof/配额 + 推导上界）

| 项目 | 变体 A 历史重建 | 变体 B 有界 stage |
|---|---:|---:|
| 固定历史（调用方） | 65,536 B | 65,536 B |
| 行暂存（prefixStage 容量/实测触及） | 0 / 0 | 4,608 B / **4,607 B** |
| group / held | 0 (字段仍在对象) | ≤16 B / ≤1 B |
| stage 位累加器/位计数 | 0 | 12 B |
| 阶段同时数据峰值（stage+group+held） | 0 | **4,623 B** |
| 含组/位状态阶段峰值 | 0 | **4,635 B（4.526 KiB）** |
| 输出 bit 暂存 outBuf（可选；本任务统一用 65,536 B） | 65,536 B | 65,536 B |
| 对象 sizeof(DeferredRowEncoder) | 536 B | 536 B |
| 必需缓冲（历史+stage+outBuf+对象） | 131,608 B | 136,216 B |
| 不含可选 outBuf | 66,072 B | 70,680 B |

- 理论 stage 载荷上界=4096 完整块×9bit=36,864bit=4,608B；由于 w=65536 的最后一块若整块相等就整行 COPY/REPEAT/CONST、无需暂存，实测最大触及 36,855bit=4,607B。把 group16(整行全等时存满16；diff_last 时 15+held1 同时得到 4623)、held1、位状态12 一并计入为 4,635B；与 4,608 差 +27B。完整对象 536B（ContainerCore 216、Stats160、RowStage48、group16 等）另列。**这些是不同口径，不能混写。**
- sizeof 表见 results/sizeof.csv：Stats160、Workspace48、DeferredRowEncoder536、Qnc2Core96、ContainerCore216、mem10::RowStage48、BitWriter72、StreamEncoderCore112、mem10::RowEncoder352（x86-64 g++ C++20，其他 ABI 可能变）。固定历史是调用方缓冲；对象里的 out core/RowStage 已含在 536 内。Crc32 表是共享只读静态，不计入。

## 5. 读审计（实际计数）

**外部读**：所有有效编码（12,438 个）externalReads==raw_bytes；按集合：YUV9 320×2 各 2,078,679,780；YUVA 119×2×4 各 187,906,340；selftest/boundary 逐行相等。**内部历史 load**（仅 stage/hist 两变体各自统计；不是外部读）：

| 集合/Profile | compare | replay(hist变体) | above(stage) | total(stage) | total(hist) | hist−stage 净增量 |
|---|---:|---:|---:|---:|---:|---:|
| YUV9 flags7 320（baseline） | 86,472,455 | 54,065,428 | 1,991,724,156 | 2,078,196,611 | 2,131,245,265 | +53,048,654 |
| YUVA flags7 119（baseline） | 70,722,572 | 22,133,819 | 117,126,429 | 187,849,001 | 209,818,983 | +21,969,982 |
| YUVA QNC2 0x05 119 | 70,722,572 | 22,133,819 | 117,126,429 | 187,849,001 | 209,818,983 | +21,969,982 |
| YUVA QNC2 0x0D 119 | 70,722,572 | 22,065,944 | 116,809,739 | 187,532,311 | 209,740,312 | +22,208,001 |
| YUVA QNC2 0x15 119 | 70,722,572 | 22,065,944 | 116,809,739 | 187,532,311 | 209,740,312 | +22,208,001 |

说明：replay 列为历史变体 A 的 replay；stage 变体 B 的 replay 恒 0。compare 两者相同。above(stage) 是 stage 变体 B 的 above；A 的 above 见 aggregates.csv（YUV9 1,990,707,382；YUVA flags7 116,962,592；ROW RUN 116,951,796）。A 的 above 与 B 不同：YUV9 A 比 B 少 1,016,774；YUVA flags7 A 比 B 少 163,837；ROW RUN A 反比 B 多 142,057（stage 的推测常量块对 above 的读取路径与 A 不同，外读不变）。净增量=A total−B total：YUV9 +53,048,654；YUVA flags7 +21,969,982；ROW RUN +22,208,001。所有数字由 aggregates.csv/矩阵 CSV 相加，非估算；没有把内部回读算进外部单读宣称。历史 stores 也在 CSV（例 YUV9 1,993,224,099 两变体相同）。y=0 行不读旧 above（只写），A/B 均如此。

## 6. ROW RUN 单独验证（重点）

### 6.1 分类与格式优先

- 真实 119 项：const_rows 36,641；repeat_run_rows 6,030；coded 163,511（coded 比 flags7 的 164,313 少 802——CONST token 数；repeat 6,030 行取代了基线一部分 COPY，常数优先处理见下）；CONST tokens 802、REPEAT tokens 743；四平面共 206,182 行全部覆盖。old45/new74 分开数见 §3.3。
- `const_same`（含 y=0 及后续相同常量行）边界证明：连续常量行合成一个 CONST_RUN count 递增，而不是 REPEAT_RUN；`const_diff`（相邻常量不同）每行/段发不同 CONST token；`almost_const_repeat`（非恒定但整行等于上一行）发 REPEAT_RUN；`const_tail_alternate`（very long constant prefix + last sample breaks both）覆盖“same 早排除但 isConst 直到末尾才排除”的推测 stage 路径；`rowrun_mix` 覆盖 C/C/R/C 切换时 flush。这些图案在边界 8,778 行与 w=65536 selftest 均与参考逐字节一致。
- 结尾仍常量：若 isConst 为真（不论 same 是否真），handleConst 优先；边界 const_same/const_diff/const_tail_alternate/rowrun_mix 与真实流中均出现常量且等于上一行（例如 flat 区域）情形——参考逐字节通过。历史仅在确定为常量时写 cv（!same），重复行不改历史，普通行 commit 后才更新历史。w=65536 ROW RUN：eq_alt repeat_rows=2、const_diff const_rows=6；0x15 与 0x0D 统计一致（payload 不同但分类相同）。
- 平面结束 flush pending：tall 测试 (1,65536) 常量覆盖 gamma(k=16) 的 count=65536；(2,65536) eq_alt 覆盖 REPEAT 大 count；全部回环；0x0D/0x15 均通过。

### 6.2 ROW RUN 延迟提交的位级/回读

- 0x0D 119 项×2 变体 238 行全字节等价参考（yuva11 syntax1）；0x15 同 238 行全字节等价参考（syntax2）并与 119 条实际流 SHA 相同（两变体相同字节；dumped 只存 hist 变体）。两种变体 summary 行数/const/repeat/tokens/payloadBits 一致。
- 历史重建 A 的 ROW RUN 只读证明：commit 位置 q 之前只读当前行，并在 q 用 hist（i<pSame）或 cv（i<q）重建；q 后外部读一次；平面 y=0 走 cv/直接写历史。stage B 的推测 block0（常量前缀）会额外读旧 above（例如 selftest w65536 const_diff QNC2 0x0D：hist_above=32=2个宽平面×16，const_tail seq 64 等），不读外部；真实流统计已计入上表 above。若行尾常量/重复，推测位丢弃，不输出、不影响历史（除非确定常量才写）。
- 未证明点：无 decoder、无非法流错误穷举；0x15 的正确性依赖 yuva11 的语法/实现（我们只独立验证延迟提交行调度在给定参考下的字节等价）。若 lead 要冻结 0x15，需 yuva11/verify11 的规范审查。

## 7. 给 c99ref11 的可核算接口/行数（已发消息）

- 接口/内存/语义见 FORMAT.md；代码 src/prefix11_codec.hpp 的 DeferredRowEncoder（begin/push_row/finish/Stats）+ Access。仅 encoder，不含 decoder。内存：history≥w（固定65536）、staged 时 prefixStage 容量≥4608、outBuf 可选、对象536B；外部单读，内部回读分列。最终 0x15 的 Profile 已实现含 gap8。
- **行数（C++ 原型，非 C99 等价）**：prefix11_codec.hpp 633 非空非注释行（708 物理行）；其中新增 deferred 逻辑（Access 结构+DeferredRowEncoder，含双模式×双变体、统计计数、baseline COPY）约 **407** 非空非注释 C++ 行。若只保留最终 ROW RUN（0x15）：
  - 两变体都保留 ≈ **290** 行（生命周期50 + ROW RUN helpers/noteStage 55 + RowRunHistAccess19 + StageAccess18 + RowRunHist27 + RowRunStage108 + state13；均为 C++ 非空非注释，含统计/状态，不含复用的 ContainerCore/BitWriter/GH/gap8）。
  - 只保留 staged 变体 ≈ **244** 行；只保留历史重建变体 ≈ **164** 行。
  - 这些是原型 C++ 的实测计行，**不能直接等同 C99 净增**；正式 C99 必须由 c99ref11 按同一功能重新计行。若坚持 800 行核心预算（c99ref10 795→余5），完整集成必然超；建议把固定历史可选 API 的净增行数单列并请 lead 决定是否进正式头，不要为守 800 删校验/压排版。
- 可复用最小代码：RowRunHistAccess、StageAccess（18/19 行）、pushRowRunHist（27 行）、pushRowRunStage（108 行）、handleConst/handleRepeat/flushRowRun、advanceRow 的 pending flush；block/GH/gap8 writer 与容器 crate 可复用现有 C99 句。测试向量：results/selftest.csv（含 w65536 对抗行）、boundary.csv（宽度 sweep）、matrix_yuv9.csv、matrix_yuva10.csv；0x15 dumped 实际字节流在 ignored build-prefix11/streams/yuva/qnc2gap8/；yuv9 流在 streams/yuv9/。可直接拷入 C99 harness 对照。

## 8. 范围、数据来源与未完成项

- 参考/回归来源：YUV9 320 raw 按 mem10 清单从 data/round6,round7,round8,round8/ui_control 与 data/round9/video 只读读取；旧45 raw 由 alpha9/items_alpha9.tsv 的 yuva420p 列指向 build-alpha9/round3_alpha_rebuild 与 round8_alpha；新74 raw 由 round10-newdata/results/newdata_items.csv 的 id,width,height + build-round10-newdata/raw/<id>/yuva420p.raw；YUVA11 119 实际 0x15 流来自 build-yuva11/streams（yuva11 本轮落盘），其参考编码/解码 API 来自研究目录 qn_yuva11.hpp（只读 include）。旧 build 的 yuva10 实际流和旧 QNC2 streams 未保留，未改旧目录；参考由旧编码器重建并核对公布合计。输入只读，无复制旧源码修改。
- 未做：固定历史 decoder；前缀/增量解码；全错误穷举；operator new 精确零计数（core 无堆容器但未测）；RSS/性能/吞吐/SIMD/CUDA；w>65536；非 flags7 的 flags 组合；RGBA 0x04/新 RGBA profile；YUV9 全宽度 sweep（仅 320 真实+w65536 对抗）；outBuf=0/更小容量的 prefix11 变体（所有实测用 65,536 B outBuf）——不要把 mem10 的该结论挪用为本轮实测。未做新留出集/泛化宣称。
- 复现：bash research/qoi-next/prefix11/tests/run_all.sh（WSL bash，默认 YUVA 4 shards/YUV9 8 shards，可用 PREFIX11_YUVA_SHARDS/PREFIX11_YUV9_SHARDS 改）。脚本重建 prefix11_tool、跑 selftest/boundary、并行真实矩阵、合并 CSV、aggregate、summarize。所有结果/summary.json 57 checks 全 PASS；outputs 由 tests/summarize.py 从 CSV/实际 SHA 现算。
- 产物：DESIGN.md、FORMAT.md、REPORT.md、src/prefix11_codec.hpp、src/prefix11_tool.cpp、tests/*、results/*.csv/log/json（selftest、boundary、matrix_yuv9、matrix_yuva10、aggregates、sizeof、gap8_actual_sha、streams_sha256、ENV、summary）。旧目录未动。
