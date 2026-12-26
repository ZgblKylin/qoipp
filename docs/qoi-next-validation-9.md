# QOI Next 第九轮验证：I420 三开关实测、alpha 四通道与复杂度/容器收敛

本轮按用户 `review-rate8` 的优先级执行：**暂缓新增压缩机制与 P2 SIMD/CUDA/LZ4，集中验证三件事——短尾 GH/标签14截断Rice/整行COPY 能否让 I420 全过、RGBA32/YUVA420P 真 alpha 能否收敛、统一容器/流式解码/固定工作区/C99 复杂度是否可控**。详细证据见 [yuv9/REPORT.md](../research/qoi-next/yuv9/REPORT.md)、[alpha9/REPORT.md](../research/qoi-next/alpha9/REPORT.md)、[container9/REPORT.md](../research/qoi-next/container9/REPORT.md)、[round9-verify/REPORT.md](../research/qoi-next/round9-verify/REPORT.md)、[round9-newdata/REPORT.md](../research/qoi-next/round9-newdata/REPORT.md) 与 [c99ref/REPORT.md](../research/qoi-next/c99ref/REPORT.md)。

## 0. 结论摘要

- **三项改动已经从估算落成真实完整码流，全部 306 条 I420 在最终组合下实际严格小于 QOY**：306 条 × 8 个 flags = **2,448 次真实编码→解码**全部通过；六列实际字节逐条等于 `review-rate8/i420.csv`，payload 位数也与独立 oracle 逐位相等。最终 `tailTagRow`（flags=7）总字节 **600,720,356 B vs QOY 759,204,270 B，−158,483,914 B（−20.8750%）**，逐流 **306 小 / 0 平 / 0 负**；其中主集 175/175、round8 留出 59/59、合成 UI 72/72。
- **你的突破口判断成立**：短尾 GH 一项就让主集从 169/175 升到 **174/175**，五个失败窗口全部翻转；`hphoto01` 再靠标签14截断 Rice 从 82,661 降到 76,939 B（仍比 QOY 多 2,797 B），最终加整行 COPY 后 **73,766 B < 74,142 B，首次胜出仅 376 B（0.5071%）**。不再需要、也不建议通过排除 UI 场景来缩减目标范围。
- **但整行 COPY 不应被无条件冻结为必选语法**：只加行 COPY（rowOnly）302/306 胜；tail+tag14 已达 305/306；最终 trio 相对 tailTag 在主集 **反而多 7,158 B**、round8 多 3,796 B，仅 UI 少 93,594 B（总净省 82,640 B），只挽回 `hphoto01` 一条。相对旧 base，最终组合有 **26 条略大（共 6,947 B，主集18、留出8、UI0）**，但仍全部小于 QOY。建议把 short-tail+tag14 作为默认收口候选，rowCOPY 保留为可选 flags 实验项，待复杂度与产品取舍再冻结。
- **RGBA32/YUVA420P 真 alpha 已补齐实际编解码，但逐流尺寸硬约束未通过**：45 项真/合成透明素材，RGBA32 `QNA9` **30,924,155 B vs QOI RGBA 41,229,854 B（−25.00%）**，逐流 **38 小 / 0 平 / 7 大**；YUVA420P **14,958,975 B vs QOY4 19,733,097 B（−24.19%）**，逐流 **16 小 / 0 平 / 29 大**。总量优势由大艺术图/大系统应用/游戏截图驱动；RGBA 小图标仍略输 QOI，YUVA 小精灵/系统资源/稀疏 alpha 多数输 QOY4。**alpha 尚不能宣布收敛，不能靠排除透明小图标掩盖。**
- **P1 容器/流式/工作区已有可运行原型，但复杂度与固定内存约束没有过**：统一容器 `QNC1 v1` 草案使 RGB8/YUV8/YUV9 flags7 的 round8 留出各 59/59 字节数不变、分片 101/101、自测 6909/6909、负向 6570 例全拒绝且不提前提交；但流式 parser 只支持 RGB8/YUV8/YUV9，合法 alpha 容器明确 `ERR_UNSUPPORTED`。YUV 编码仍有 **`65,536+2w` B** 动态行缓冲（解码 `2w`），不是原计划的固定内存；推荐改为调用方提供显式工作区并正式修订约束。最小 C99 参考单头 **923 计行 vs 800 预算，超 123 行**（RGB/RGBA 子集 516≤600），统一容器尚未纳入 800 行预算。
- **进入性能工程的判据尚未全部满足**：核心 I420 尺寸已实际 306/306（RGB24 第八轮已 164/164），但 alpha 逐流仍有 7/45 与 29/45 失败，固定工作区/统一 alpha 流式/C99 800 行也未收敛。建议第十轮**不增加新压缩机制**，只做简化、alpha 小图补救、统一容器与复杂度收口；这些完成后再正式启动 SIMD/CUDA/性能工程。

## 1. YUV9：三开关完整码流与八配置消融

### 1.1 实际语法（`QNY9` v2，完整规范见 yuv9/FORMAT.md）

- 20 B 头 + LSB-first 位流 + 12 B 尾（u32 `payload_bits` + u32 `total_bytes` + u32 CRC-32 覆盖 `[0,total-4)`）。magic `QNY9`、version=2、layout=0；flags bit0=短尾GH、bit1=标签14截断Rice、bit2=整行COPY，bits3..7 必须0。旧 `QNY8` v1 与 `QNY9` v2 双向以 `bad_magic` 拒绝 4/4；flags=0 的 QNY9 载荷与旧 YUV8 `up` 逐位相同。
- **短尾 GH**：行尾 n=1..15 继续用 LEFT/UP、定宽/Rice 选择，计算公式 16 换 n；短尾不并入跨块 RUN、即使零残差也正常写标签。仅此项主集169→174，五个窗口翻转；全306真实数据覆盖 n=1..15 每一种余数（210,607 个短尾块；主集 n=7 的空白由 round8 补足）。
- **标签14截断 Rice**：原 k=6（占全部完整块约0.14%）替换为每 ZigZag u：u<4 写 u 个0再1（u+1 bit），u≥4 写 `0000`+8 bit u（12 bit）；保留 Rice k=0..5/定宽档；LEFT 与嵌套 UP 同用；解码拒绝转义后 u<4 非规范。仅标签14使 UI 66→72、主集剩 hphoto01 一条失败。
- **整行 COPY**：每分量平面除首行外，每行先写1bit；1=整行逐样本等于上一行，省略该行全部载荷；0=正常编码；首行不写该位。无回读输入、无回填。

### 1.2 全量实际结果（306 条×8 flags=2448 次真实往返）

| flags | 配置 | 主集175 字节/胜 | round8 59 字节/胜 | UI72 字节/胜 | 全306 字节/胜 | 相对旧base回退流数/增量 |
|---:|---|---:|---:|---:|---:|---:|
| 0 | base（旧YUV8） | 419,488,078 / 169 | 176,862,032 / 59 | 10,632,394 / 66 | 606,982,504 / 294 | 0 / 0 B |
| 1 | tail | 418,647,887 / 174 | 176,346,810 / 59 | 10,632,394 / 66 | 605,627,091 / 299 | 0 / 0 B |
| 2 | tagOnly（可选） | 417,208,349 / 173 | 174,984,618 / 59 | 9,965,991 / 72 | 602,158,958 / 304 | 4 / 993 B |
| 3 | tailTag | 416,367,848 / 174 | 174,469,157 / 59 | 9,965,991 / 72 | 600,802,996 / 305 | 4 / 993 B |
| 4 | rowOnly | 419,437,375 / 174 | 176,834,879 / 59 | 10,538,796 / 69 | 606,811,050 / 302 | 244 / 101,607 B |
| 5 | tailRow | 418,655,048 / 174 | 176,350,612 / 59 | 10,538,796 / 69 | 605,544,456 / 302 | 196 / 79,884 B |
| 6 | tagRow（可选） | 417,157,655 / 175 | 174,957,465 / 59 | 9,872,397 / 72 | 601,987,517 / 306 | 32 / 8,802 B |
| **7** | **tailTagRow** | **416,375,006 / 175** | **174,472,953 / 59** | **9,872,397 / 72** | **600,720,356 / 306** | **26 / 6,947 B** |

对 QOY 总节省：tailTag 158,401,274 B（20.8641%），最终 tailTagRow 158,483,914 B（20.8750%）。最小胜出为 `hphoto01` 的 +376 B；其余所有最终组合胜出余量均大于它。三项全开相对旧 base 总省 6,262,148 B；其中短尾约1.36MB、标签14约4.82MB、行COPY净约0.083MB。`rowOnly`/`tailRow` 作为单独消融有 244/196 条相对 base 回退、相对 QOY 仅302胜，说明行COPY必须与其它两项组合且本身非稳定增益。

焦点样本实际字节（B；均完整码流）：

| id | QOY | 旧base | tail | tailTag | 最终tailTagRow |
|---|---:|---:|---:|---:|---:|
| win07 | 146,026 | 146,589 | 139,030 | 117,027 | 111,674 |
| win08 | 51,024 | 58,890 | 40,426 | 36,153 | 32,357 |
| win09 | 77,348 | 79,880 | 76,240 | 62,304 | 59,868 |
| win10 | 106,113 | 107,219 | 103,578 | 85,343 | 83,202 |
| win12 | 109,442 | 111,167 | 104,621 | 86,085 | 83,819 |
| hphoto01 | 74,142 | 82,661 | 82,661 | 76,939 | **73,766（−376，0.5071%）** |

验证：codec 自身边界 **2510/2510**、错误负向 **2504/2504**、版本拒绝4/4；2448次单遍trace/byte/oracle bits/decode stats全过。最大行宽7641，YUV9两行缓冲15,282B+64KiB固定输出缓冲；没有整图预扫描/回填。完整逐流矩阵与回退列表见 yuv9 结果目录。

### 1.3 独立复核（round9-verify）

- **独立估算**：不调用 PS1、从 REVIEW 文字重写的独立 C++ 估算器：306 条全部14列与 `review-rate8/i420.csv` 逐项 **mismatch=0**；原 `i420.ps1` 重跑输出也与CSV/独立值全等；独立估算的8种flags与codec oracle的306×8×2项 expected/payload_bits **mismatch=0**。
- **从零独立解析/解码/重编码实际流：1490条全部逐字节通过**——codec导出 flags7 `tailTagRow` **306/306**；主集+留出5个消融配置（base/tail/tailTag/rowOnly/tailRow）**234×5=1170/1170**；round9新视频14条flags7 **14/14**。覆盖流全部header/容器通过、独立解码raw逐字节相等、独立重编码逐字节等于实际流、固定开销恰32B、实际字节=估算/清单。
- **严格胜负**：flags7 306/306，总600,720,356 B vs QOY759,204,270（−20.8750%）；主集175/175（−21.0931%）、留出59/59（−19.7662%）、UI72/72（−29.8319%）。独立消融：base 228/234胜（仅6失败）、tail/tailTag/rowOnly/tailRow各233/234胜（仅hphoto01）；总字节见§1.2。
- **独立负向1740/1740**：版本/flags与新旧互拒、标签14非法u<4/非规范转义、ROWCOPY行位/首行、全1..15短尾、宽度1..47×高1..3×flags0..7的1128例几何、截断/位翻转/尾随/CRC/位长/补零/RUN越界/Rice越界。
- **独立单遍审计**：flags7 306条共 **1,004,616行**各读一次、**9,632次**已刷新输出前缀校验0失败、输出与导出流逐字节相等、编码分配恒为65,536+2w B（306/306，最大80,818B@w=7641）。编码单遍成立；**解码需先读尾/全流CRC再输出，不是不可回退流式输入解码器**（容器9流式原型见§3）。
- **独立覆盖范围限制**：独立从零重编码的消融只覆盖main+holdout234×5配置；UI72仅独立验证flags7实际流与估算；flags2 tagOnly/flags6 tagRow未独立生成全量实际流，只有估算、codec自身全量矩阵oracle与合成/小几何测试。codec自身矩阵是306×8=2448全实际；两套证据覆盖范围不同，不混写。复核初版独立重编码器在无短尾GH时漏flush pending RUN造成170/234假差异，按FORMAT修正后234/234；非codec差异。

### 1.4 补充新分布：14 条全新视频帧（不计入306）

round9-newdata 从 Downloads 的全新录屏/4K测试视频抽 14 条 I420（8条842×1050录屏、6条3840×2160，原始85,258,800B）；非auto、非照片、同源多帧时间相关，只作补充泛化。YUV9 flags7 实际 **14/14往返/位数/trace** 并 **14/14严格小于 QOY**：18,207,831 vs 23,635,989 B，**−5,428,158 B（−22.9656%）**；最差仍省13.85%。未混入306汇总。

## 2. Alpha 四通道：QNA9 完整实际码流与真实基线

### 2.1 语料与上游

- **45项，46,097,120 px**：legacy15（旧round3 alpha按未改corpus源重建：8真实Windows透明系统资产+7合成；alpha统计15/15与旧记录一致，旧QOI字节15/15一致）、round8_alpha3（HYP真实窗口alpha 8..255、2张游戏截图约64%半透明）、**round9_holdout 27项全新来源真实透明PNG**（4艺术1152×2048、8个30×30精灵、1 logo、7系统资源、7系统应用大图；全部alpha变化，源SHA/文件夹与旧素材零重叠）。总计38真实+7合成；43项alpha变化、2项常量；像素加权A=0约40.3%、A=255约20.6%、部分透明约39.2%。
- 上游均为原版完整码流：`third_party/qoi.h` channels=4 真QOI RGBA32（14+8B头尾，总41,229,854B）与 `third_party/qoy.h` channels=4 YCbCr420A 真QOY4（含头尾，总19,733,097B）。45项上游QOI/QOY4及候选QNA9都encode→decode逐字节exact；QOY4总计与newdata独立计算一致，旧15项QOI 2,792,912B/QOY4 1,291,191B/QOY3 817,402B与第五轮记录一致。
- **alpha不再使用扁平化诊断**：候选QNA9 layout0=RGBA32/RGBA无丢失，layout1=YUVA420P四平面Y|U|V|A、A全分辨率直通不子采样；旧扁平化alpha_varying不再计入此处结论。

### 2.2 QNA9 语法与实现

- 独立实验容器 `QNA9` v1：20B头（magic QNA9/version1/layout0 RGBA32或1 YUVA420P/flags bit0=ALPHA/header_bytes=20/宽高/header CRC）+LSB-first载荷+12B尾（payload_bits u64+payload CRC32）；总32B开销计入。
- RGBA32：8像素组四模式——`GW8_4`（四通道可逆域）、长RUN、变化掩码+QOI RGBA码字（INDEX/DIFF/LUMA/RGB/RGBA，prev=(0,0,0,255)）、COPY_UP（32B整组）；短尾使用1bit same+QOI RGBA码字，比初版raw32bit/px显著降低稀疏透明/窄图开销。
- YUVA420P：Y/U/V/A四平面各独立全分辨率A行状态；GH16定宽/Rice+行内零RUN+块级LEFT/UP，每行1bit COPY_ROW；A无专用预测器/子采样。只有一套C++实现；尚无独立成品解码互操作（独立C99参考仍在收尾，见§4）。

### 2.3 实际结果（所有完整码流含候选32B、上游QOI/QOY头尾）

| 数据集 | 项 | RGBA候选 vs QOI RGBA | 差% | RGBA胜/平/负 | YUVA候选 vs QOY4 | 差% | YUVA胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---:|
| legacy15 | 15 | 1,615,220 vs 2,792,912 | −42.17% | 12/0/3 | 1,086,783 vs 1,291,191 | −15.83% | 3/0/12 |
| round8_alpha | 3 | 10,760,269 vs 12,888,896 | −16.52% | 3/0/0 | 4,627,646 vs 6,823,870 | −32.18% | 3/0/0 |
| round9_holdout | 27 | 18,548,666 vs 25,548,046 | −27.40% | 23/0/4 | 9,244,546 vs 11,618,036 | −20.43% | 10/0/17 |
| **合计** | **45** | **30,924,155 vs 41,229,854** | **−25.00%** | **38/0/7** | **14,958,975 vs 19,733,097** | **−24.19%** | **16/0/29** |

- **硬约束逐流未过**。RGBA输7条：legacy真实系统图标 `real_icon_ignore`(+370B)、`real_icon_ribbon`(+573)、`real_icon_family`(+1570)、新小精灵 `r9a08`(+2B)、`r9a10`(+1B)、新系统资源 `r9a13`(+566)、`r9a14`(+352)。YUVA输29条：legacy12/15（仅splash/ramp/radial胜）、round8 0负（3/3全胜）、round9 17/27输（30×30精灵0/8、logo0/1、sysres0/7、sysapps6/7胜其中r9a25+4680）；主要损失在小图/稀疏透明alpha，大图/游戏/连续alpha明显受益。未挑图、未排除透明内容。
- alpha成本：45项候选YUVA A平面精确2,885,928B（0.5008bpp，为QOY alpha增量4,154,387B的0.695×）；候选YUV部分12,071,586B，为QOY3无alpha基线15,578,710B的0.775×。RGBA候选含alpha 30,924,155B仍比QOI RGB-only 31,715,771B少2.50%；这说明alpha编码整体方向有潜力，但逐流小图问题真实存在。
- 验证：`alpha9_test` **4881 checks/0 failures**（25尺寸×6图案×2布局=300案例、42 crafted负例、1539整前缀拒绝）；45项候选RGBA/YUVA/QOI/QOY4全部往返exact、artifact SHA审计270/270通过。

## 3. 统一容器、流式解码与工作区

### 3.1 QNC1 v1 草案与实测

- 当前 QNRG、QNY8/QNY9、QNA9 都是20+12B但字段/CRC/错误不统一。QNC1 v1 草案：magic `QNC1`, version1, layout仅0/1，u16 flags：bit0=ALPHA，bits1..3 syntax（0 QNRG/RGB8、1 QNY8、2 QNY9、3 QNA9 RGBA32、4 QNA9 YUVA420P），bits4..6镜像YUV9三开关，bits7..15保留必须0；20B头含header_crc、12B尾含u64 payload_bits与全流CRC-32覆盖`[0,total-4)`。旧magic在统一解码器返回`ERR_LEGACY`，只能经显式适配器迁移；C++原型迁移保持payload不变、只重写头尾/CRC。
- 真实 round8 留出迁移→流式逐字节：RGB8 **59/59，373,124,116B**；YUV8 **59/59，176,862,032B**；YUV9 flags7 **59/59，174,472,953B**，均与已发布/新实际流长度完全一致。每模式分片测试101/101（7样本×1/3/7/64/257/4096/整条 + 其余按整条），共303/303通过；整条流式解码全部exact且只在`finish()`完成CRC/长度/补零检查后`committed`。
- 原型自测 **6909 checks/0 fail**，840 fuzz；合成穷举负向 **6570例**（截断730、头翻转960、载荷翻转4304、尾payload_bits翻384、尾CRC翻192）全部拒绝且未提交；尾payload_bits错误在偏移N−4报ERR_BITS，尾CRC错误在最后字节N报ERR_CRC。语义：**未提交前输出不可交付**（tentative写入调用方整幅raw，`finish()`成功才提交）；支持增量校验/分片但QNC1 v1不支持检查尾前逐块提交。
- alpha映射探针27/0：QNA9 RGBA/YUVA经迁移后字节数/载荷位/大小不变；但QNC1流式parser当前未实现syntax3/4，在flags字节明确`ERR_UNSUPPORTED`而非静默忽略A。真实流只验round8留出59项×3模式，主集未统一重跑；YUV9 flags0..6只合成fuzz。

### 3.2 固定工作区：事实、选择与建议

- 原计划要求核心不分配堆、历史窗口与宽度无关。实测：RGB8编码器固定 `sizeof=53,776B`、堆分配0；RGB解码输出由调用方提供整幅raw，状态固定。YUV8/YUV9编码每次 **3次分配、65,536+2w B**（w=64→65,664；w=65536→196,608），解码2次分配=2w（w=64→128；w=65536→131,072）。所以**固定内存约束在YUV上尚未恢复，只是有界线性行内存**。
- 三选项：固定工作区上限（超宽需回退/禁用UP，可能影响码率）；调用方提供workspace；正式放宽原约束。**本轮建议：采用调用方提供workspace，并把约束明确改为“核心无隐藏堆；编码两行缓冲上界65536+2w B、解码2w B，由调用方提供或显式传入”**；固定上限只作嵌入式可选封装，不建议将其作为主路径默认（超宽回退码率未实测）。这是对原qoi-next-plan字面约束的正式修订建议，尚待用户确认，不能声称原固定内存门槛已通过。

## 4. 最小C99参考与复杂度预算

- 现状：`research/qoi-next/c99ref/qoi_next.h` 单头文件实现 RGB24/RGBA32/RGBA四模式、I420/YUVA420P（含YUV9 flags与新alpha短尾），按非空/非纯注释计行：**总923行**（shared_core135、RGB/RGBA381、YUVA/YUV382、public_api25）；RGB/RGBA子集516（含API541）仍≤600，但加入YUV后总923 **超过800预算123行**。仅头文件，不计CLI `qnref.c`129行；C99头目前也不实现QNC1统一容器（仍是各实验容器magic）。
- **最终timebox测试 passed=true、failures=0**（151.3s）：合成 **2534例**（RGB227、RGBA227、YUVA224、I420 flags0..7共1856）C99编码与C++逐字节2534/2534、C99解码C++流2534/2534、C++解码C99流2534/2534；真实RGB24 round8留出59条官方实际流双向逐字节59/59，主集时间盒抽5/105通过；真实I420抽12/234条flags7双向12/12，另2张真实图×flags0..7共16/16；真实alpha取legacy15+round9前6共21项×2布局=42条流，与alpha9 C++编码逐字节42/42、C99解码C++=raw 42/42、C++解码C99=raw 42/42。负向637/637拒绝、12/12手写合法控制流通过。这为QNA9提供了第二套独立C99解码互操作证据；但真实集为时间盒抽样，不是全量对账。
- 统一容器额外复杂度：C++原型QNC1容器+迁移约 **417计行**（282+135），流式状态机+3 parser571行；若硬性把统一容器纳入两页/800行核心预算，现有实现不可能达标。建议规范先分成“核心payload参考实现”与“统一容器适配层”两本预算或明确放宽，并削减非最终flags/重复路径后再核行。**无论采用哪种口径，本轮复杂度目标未通过。**

## 5. 独立新素材（P1）与覆盖边界

- 新素材确实找到但只在部分场景独立：**27项真实透明**（新来源哈希/文件夹零重叠，已用于alpha9留出）与**14条新视频帧**（全新录屏/4K测试视频，已用于YUV9补充）；无新独立auto片段，无新CUA窗口；旧70帧不能冒充留出。
- 视频14帧同源多帧时间相关，只有2个源视频；透明27项偏系统图标/插画/大应用图，非自然照片/真实窗口总体；新集为独立文件级/来源文件夹级，不是大规模独立分布。没有新数据可用于声称auto泛化。

## 6. 回答审阅意见与下一步建议

1. **短尾 GH 是最有效的改动之一，应保留并冻结**：真实码流确认它修复五个窗口，且没有引入额外长度字段；所有余数1..15有真实覆盖。取消“排除小窗口/缩减固定帧头”的优先考虑是合理的，剩余差距主要来自载荷。
2. **标签14截断 Rice 也很有效，建议保留**：仅加它（tailTag）就从 tail 的299/306胜提升到305/306胜，主集仅hphoto01失败、UI六条全部修复；总字节再省约4.82MB（相对tail）。用新版本/flag区分旧k6码流与拒绝u<4非规范是必要工程代价。
3. **整行 COPY 作为独立消融值得保留选项，但暂不建议强制为所有流的默认语法**：它使最终尺寸硬约束在已测306条全过（且新14视频14/14），这是重要结果；但总增益仅约82KB、26条相对旧base回退、最小余量376B，且占行位/规则复杂度。建议最终容器保留该 flag，默认/冻结策略等复杂度与产品取舍决定；不要用未计信令的逐流oracle选择来宣称额外收益。
4. **不建议把 alpha 失败藏在大图总量里**：RGBA32已证明小图之外有实质收益且有完整实现；YUVA仍仅16/45胜，必须补强小图/稀疏alpha编码或设计有信令的帧级模式选择，不能宣称alpha已收敛，也不能排除UI小图。
5. **性能工程暂不启动**：RGB与I420尺寸证据已很强，但alpha逐流、固定工作区、统一alpha流式、C99 800行都未收敛。第十轮应停止新增压缩机制，围绕这些收口；若下轮alpha仍不能达到可接受边界，应按用户此前约定明确范围/取舍，而不是盲目进入SIMD。
6. **建议的最终容器决策由用户确认**：QNC1 magic/version/layout/flags/CRC/alpha语义目前只是草案；可保留三开关flags、始终ALPHA位明确、旧magic显式迁移。固定内存建议改为调用方workspace；若用户坚持原“与宽度无关固定核心”则当前YUV候选仍未通过该P1，需要继续改写而非改名通过。

## 7. 产物索引与复现

| 工作流 | 报告/规范 | 关键实际结果 |
|---|---|---|
| YUV9 | [yuv9/REPORT.md](../research/qoi-next/yuv9/REPORT.md)、[yuv9/FORMAT.md](../research/qoi-next/yuv9/FORMAT.md) | [ablation_by_dataset.csv](../research/qoi-next/yuv9/results/ablation_by_dataset.csv)、[focus_transitions.csv](../research/qoi-next/yuv9/results/focus_transitions.csv)、[round9_newdata_summary.json](../research/qoi-next/yuv9/results/round9_newdata_summary.json) |
| Alpha9 | [alpha9/REPORT.md](../research/qoi-next/alpha9/REPORT.md)、[alpha9/FORMAT.md](../research/qoi-next/alpha9/FORMAT.md) | [comparison.csv](../research/qoi-next/alpha9/results/comparison.csv)、[summary.json](../research/qoi-next/alpha9/results/summary.json) |
| 容器/工作区 | [container9/REPORT.md](../research/qoi-next/container9/REPORT.md)、[container9/DESIGN.md](../research/qoi-next/container9/DESIGN.md) | [summary.json](../research/qoi-next/container9/results/summary.json)、[workspace_measurements.csv](../research/qoi-next/container9/results/workspace_measurements.csv) |
| 独立复核 | [round9-verify/REPORT.md](../research/qoi-next/round9-verify/REPORT.md) | `estimate_review8.*`、`stream_verify_yuv9.*`、`negative_tests_yuv9.csv`、矩阵复核输出 |
| C99参考 | [c99ref/REPORT.md](../research/qoi-next/c99ref/REPORT.md)、[qoi_next.h](../research/qoi-next/c99ref/qoi_next.h) | [line_count.txt](../research/qoi-next/c99ref/results/line_count.txt)、results下互操作/测试汇总 |
| 新素材 | [round9-newdata/REPORT.md](../research/qoi-next/round9-newdata/REPORT.md) | `results/alpha_upstream.*`、`results/video_*`；raw在ignored `bin/qoi-next-research/data/round9/` |

原始raw/实际码流/编译物均在 ignored bin；复现入口各报告给出（yuv9 `src/run_all.sh`、alpha9 `run_all.sh`、container9 `run_all.sh`、round9-verify/run脚本）。本轮收尾清理构建物/日志/进度草稿/缓存，保留ignored数据与review文件，并仅暂存不commit。

前序报告：[第一轮](qoi-next-evaluation.md)、[第二轮](qoi-next-validation-2.md)、[第三轮](qoi-next-validation-3.md)、[第四轮](qoi-next-validation-4.md)、[第五轮](qoi-next-validation-5.md)、[第六轮](qoi-next-validation-6.md)、[第七轮](qoi-next-validation-7.md)、[第八轮](qoi-next-validation-8.md)。
