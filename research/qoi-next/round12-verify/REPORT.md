# 第十二轮独立复核 VERIFY12：798 行 C99 简化版与 873 行正式版语义等价审计

- 共享任务：`task-64`（owner `verify12`）；Timeline tree：`tree-12baf26830d48f66`；分支 `feat-qoi-next`；基线 `c7fd824`。
- 写入范围：仅 `research/qoi-next/round12-verify/` 与 ignored `bin/qoi-next-research/round12-verify/`；未修改实现者目录，未 `git add/commit/stage`。
- 结论先行：**798 行简化版（SHA-256 `D8D2A97724BED62775BA1F0EAEF21D774EA16F4607E8B00CB4CD72905BAB84F0`）在本次可复现的静态审阅、合成/边界差分、手写合法与非法位流、全量实际流（按记录重建）及 sanitizer 范围内，与冻结的 `c7fd824` 873 行头（SHA-256 `88ECA7A0AC320258E31383DC08B931F3893864E5F28B4C51C17881B6B00342B8`）未观察到任何编码码流、解码 raw、头/desc 或错误码差异。** `c99ref12/qoi_next.h` 与本轮被验证的 798 头逐字节相同，其 final 副本也复跑了全部差分套件。
- 范围声明：只验证四个正式布局 RGB24/RGBA32/I420/YUVA420P。4:4:4、4:2:2 未实现、未验证；未新增 packed/hybrid；无 SIMD/CUDA；**没有性能结论**；本报告中所有字节/位数均为实际测量或实际流记录，不含估算收益。全部旧 45 + 旧第十轮 74（119）与 round11 新 25 都是设计集，不是新自然透明留出；没有把软件图形冒充自然素材。

## 1. 产物身份、预算与严格编译

| 项 | 实测 | 证据 |
|---|---|---|
| ignored 798 头 SHA-256 | `D8D2A97724BED62775BA1F0EAEF21D774EA16F4607E8B00CB4CD72905BAB84F0` | `results/`、构建快照 `build/new/qoi_next.h` |
| 旧 873 头 SHA-256 | `88ECA7A0AC320258E31383DC08B931F3893864E5F28B4C51C17881B6B00342B8` | 从 git `c7fd824` 提取并与 `research/qoi-next/c99ref11/qoi_next.h` `cmp` 一致（`build/old/qoi_next.h`） |
| c99ref12 final 头 | 同一 SHA `D8D2...B84F0` | `build/final/qoi_next.h` 与 `build/new` `cmp` 相同 |
| 原 `count_lines.py --functions` | **798 counted / 800 预算（余 2）**；脚本报 852 physical；模块 29 / 66 / 270 / 303 / 130；CLI `qnref.c` 117 counted 不计预算 | `results/count_lines_798.txt` |
| 物理行口径细节 | 文件 36,425 B，851 个 `\n` 且以换行结尾；脚本 `split('\n')` 得 852 个元素（最后为空尾）故报“852 physical”；`wc -l` 为 851 | 本报告如实记录两种口径，未改计行脚本 |
| `simplify.patch` | 在 Linux tmp 从旧 873 头应用成功（rc=0），产物与 798 头逐字节相同 | `patchcheck`；原文件 SHA `62FEA67D...` |
| 严格 C99 | `gcc 16.2.1 -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror`：旧 873、798 副本、c99ref12 final 均 rc=0且 stderr **0 字节** | `build/{old,new,final}/strict.log`（0 B）；`compile_probe.c` |

`count_lines.py` 的 852 是它自己的 `len(text.split('\n'))` 口径（带尾空元素），不是 852 个非空行；非空非注释仍是 798，未变化。

## 2. 独立复核方法（不复用实现者测试作独立证据）

- 自建 `diff_driver.c`：分别包含冻结旧 873 头或 798 头，各自独立编译为 `cli798_old` / `cli798_new` / `cli798_final`。两实现不共享任何代码；公共 API 调用、原始 raw 生成、期望位流与错误码判定均在外部 Python 中完成。
- 自建 `verifylib.py`：独立 QNC2 外壳/CRC/ULEB 实现、位写器、四布局 raw 生成器（含边界尺寸、极端值、调色板/alpha/行重复/run/稀疏残差等）。
- 自建 `crafted.py` + `test_crafted.py`：按规范独立实现的 Python 位流构造器与期望 raw 计算（不调用 C 解码器生成期望），专门构造**非规范编码器未必产生**但语法合法的流：零宽 GW、MASK=0、全部 QOI 码字、REF17/INDEX2 状态、任意 RUN 计数、COPY_UP、短尾、I420 全部 GH 标签/zero-run/COPY_ROW/UP、YUVA 行包络、gap8、gamma 边界等。
- `test_diff.py` 差分 fuzz；`test_negative.py` 错误/畸形/变异；`unit_internal.c` 直接测试 798 静态位写/gap/gamma/扩容/表；`failalloc.c` 替换实现内分配器逐点注入失败；`make_instr.py`/`collect_coverage.py` 只在 ignored build 中编译带计数器的 798 副本用于动态覆盖证据。
- 旧 873 是本轮第二实现基线；对实际流另有 tracked `comparison.csv` / `r11_candidates_actual.csv` / `rgb8_round8_holdout_streams.csv` 的记录 SHA/bytes 交叉对账。没有用“实现者 decoder 自证”：另见 §6 两实现分别解码与旧流实际记录核对。

## 3. 四项简化的静态审阅（风险审计）

| 简化 | 核对要点 | 结论/证据 |
|---|---|---|
| RGB/RGBA 统一解码、GW 线性逆变换与前缀累加 | 前缀映射 0/10/110/111 与枚举 GW/RUN/MASK/COPY 对应；GW 的域空间 (R−G,G,B−G[,A]) 初始化/行首归零/跨组由真实上一像素恢复；RUN/MASK/COPY 不更新 left 但下一 GW 取真实上一像素；GW/COPY/RGB 短尾普通更新、MASK/短尾 changed 显式更新的无条件/条件规则；`qn_gpix` 去掉写 px 后所有调用点改从 `st.prev` 取字节；0xFE 在 RGBA 保留旧 A、0xFF 在 RGB 拒绝；INDEX 对 RGB EMPTY 拒绝、RGBA 零槽合法；INDEX2 校验先于写表。 | 静态逐行对照旧 873；手写构造覆盖行首零 GW（RGBA 行首左值0得 00000000 而非初始 prev 000000FF）、非零/混合宽度 GW、MASK=0/部分/全、COPY_UP 第0行拒绝/hist 边界49152、RUN 至多256组与越界、全部码字（INDEX/DIFF/LUMA/RGB32/REF17/RGBA40/INDEX2）及跨表状态、短尾 same/changed；2,432 例预测 raw 与旧/新两解码器全等；2,525 例差分编码逐字节相同。未发现状态偏差/UB。 |
| 单个 64-bit 累加器 `qn_put` | 非零字段公共可达最长40bit（RGBA literal/REF17/MASK/尾 RGBA），进入时 `have≤7`，最高 39+7=46 <64；零字段 `v==0` 时 C 的 `if(v)` 跳过 `1ull<<n`，长一元零可 >64（实测直接覆盖 n=255/300）；`have` 在排空循环后 <8，n 最大300，无无符号溢出；`1ull<<n` 对非零 n≤40 合法；旧 `qn_putv` 32→余位拆分与新一次写40位输出位序相同；`qn_finish` 用 `qn_put(0,8-have)` 补零且错误路径等价；删除的 `w.bits` 旧实现只写不读。 | 直接随机 40,000 次调用序列 + 显式 have=0..7×{1,7,8,31,32,40 bit,255/300 zero} 对照逐位参考：一致；8,000 组 gap 测长/发射/参考位串一致；实际 RGB59/RGBA119/YUVA119/25差分流等历经大量40-bit字段；ASan/UBSan 无报告。**风险注记**：`qn_put` 是 static 内部函数，前置条件“非零字段≤40bit”由调用点保证；若未来新增调用传非零 n≥64 则 `1ull<<n` 会成为 UB，应由评审/测试约束；当前公共 API 不可达，不构成本轮缺陷。 |
| `qn_grow` 溢出保护 | `cap>SIZE_MAX/2` 时先置 err 返回，不再 `cap*=2`；保留正常翻倍/失败 err 语义；cap==SIZE_MAX/2 的翻倍仍可表示（2^64−2）。 | `unit_internal` 直接构造 `cap=SIZE_MAX/2+2, n=cap−1, extra=2`、`extra=SIZE_MAX/2+3` 均立即 err 且 cap/p 不变；正常分配成功；`failalloc` 17 例所有 realloc 失败点返回 CAPACITY、out=NULL/size0，旧/新逐行相同；ASan leak 0。 |
| gap8 估长/发射共享 + I420 不估 gap + 反向 flags 映射 | `qn_gap(NULL,u,n)` 返回位长与带 writer 发射共用同一零段/首一/gamma/非零字节循环；旧 `qn_gap_len` 同式；gap8 条件严格短于旧候选 `<`；pred_up 用 `gu<gl`（平手 LEFT）；无 up 时 pred_up=0；I420 flags7 路径 `gap8=0` 不调用 `qn_gap`/不接受 inner15；flags 反映射用正向表函数。 | 8,000 组随机字节数组：NULL 测长 == writer 返回位长 == writer 实际总位 == 独立参考位串；2,432 手写流含 gap8 LEFT/UP/零段结尾/非零残差/短尾全零 gap8 与 I420 gap8 拒绝；动态覆盖：I420 的 block_gap8_selected/pred_up/pred_left/gap_get_called/gap_get_nonzero/gap measure+emit 计数全部 **0**，YUVA 同计数分别 >0（见 §5）；`qn_flags_fmt` 反向映射对四值和 0x04/0x0D/0x1C/0x2C 等经解析/负向验证。 |

其他静态核对：公共枚举/结构体/函数签名与旧873一致（同一 `diff_driver.c` 可分别编译链接二者）；API 头部声明仅注释改动与 `QOI_NEXT_ROW_RUN` 注释由 0x0D 更正为 0x15（值仍 1）；新增简化未引入递归、未定义移位、越界索引（INDEX2 的 tab2 索引 `(b&15)|(hi<<4)` 0..255；`qn_gpix` REF17 `(b&31)|(hi<<5)` 0..63；GW `p[j-ch]` 仅在 k>0 或非行首使用）。

## 4. 差分、负向与工具证据

| 套件 | 规模 | 旧 vs 新结果 | 证据文件 |
|---|---:|---|---|
| 差分 fuzz：四布局×尺寸/图案/边界 | **2,525 失败 0**（2,408 合成+边界 + 117 YUVA rowrun gamma/run） | 2,525/2,525 编码流逐字节相同；每个流旧/新两解码器 raw 等于输入、desc 一致；编码后 header/own解析一致 | `results/fuzz_diff.json`, `fuzz_diff_cases.csv` |
| 合成 fuzz 分布 | RGB578 / RGBA578 / I420626 / YUVA743；raw 合计 37,085,955 B，编码流 19,246,501 B | 全过 | 同上 |
| 手写合法位流（非 canonical 为主） | **2,432**（RGB767 / RGBA334 / I420690 / YUVA641） | 每例旧/新×（KEEP、native）均 ret=0、raw=预测、desc正确；0 fail | `results/crafted_diff.json` |
| 负向/畸形/变异 | **14,597 断言**（hdr1473，dec/flag/uleb/等余；详见 JSON by_category） | 旧/新错误码/desc/输出空/成功 raw 全部一致；显式期望目标 0 miss；0 fail | `results/negative_diff.json` |
| 命中错误码 | OK/OK3780, ARG28, MAGIC1161, LEGACY21, FLAGS485, GRAMMAR742, LIMIT443, DIMENSIONS70, TRUNCATED2696, TRAILING886, PADDING160, CRC621, BITS17, PREFIX833, RUN1150 | 旧=新逐类 | 同上 code_histogram |
| 内部位写/gap/gamma/grow/表 | **24,684 检查** | 普通构建与 ASan+UBSan 均 0 fail | `results/unit_internal.txt`, `unit_internal_san.txt` |
| 分配失败注入 | 17 例四布局×尺寸×图案，每个 realloc/malloc 失败点 | 旧/新输出逐行一致；失败点=CAPACITY、out=NULL/desc清零；成功点逐字节同基线；ASan/UBSan+Leak 全过 | `results/failalloc_old.txt`, `failalloc_new.txt` |
| ASan+UBSan（798 副本） | fuzz2525 + crafted2432 + negative14597 | 三套全部 rc=0、0 fail，无 sanitizer 报告/leak | `*_asan.json`, `*_asan.log` |
| c99ref12 final 副本 | fuzz2525 + crafted2432 + negative14597 | 全部 0 fail | `*_final.json`, `*_final.log` |

负向套件具体覆盖：256 个 flags 值全部（允许4值/其余 ERR_FLAGS）、7 个旧 magic + 随机短头、ULEB 截断/末零/超限/3字节续位组合145项、CRC 逐尾字节位翻转/零尾、截断每个头/载荷边界、尾随多字节/尾后附加、补零各未用高位单置/全置及补零+CRC/尾随优先级、全部 out_format 误配、12个NULL参数、15项 encode descriptor 非法矩阵；变异包括小流逐位翻转（含头部）、随机多字节变异、随机 payload 垃圾；目标非法语法覆盖 RGB EMPTY INDEX、非法首字节类、RGBA 0xF0..0xFD、非法 INDEX2、RUN 越界、COPY 首行/hist 越界、I420 gap8 拒绝/首行 UP 各 inner、I420 zero-run 短尾/计数溢出/Rice 溢出/tag14 非规范、YUVA repeat首行/const run越界/gap8 pred_up首行/零残差/零段越界/gamma一元溢出/重复 run 越界等。

## 5. 动态分支覆盖（仅作为“路径确实跑到”的证据）

用只在 ignored build 编译的 798 带计数器副本（计数器只增不改语义；`make_instr.py` 记录全部注入点，tracked 头未动），对完整 fuzz+crafted 语料运行，得到 67 个命名计数中 **65 个 >0**（编码端+解码端；crafted 每例跑 KEEP/native 两次故部分值为 2×）。关键计数（总）：

- QOI 码字编码选择：INDEX 223,118 / DIFF 82,695 / LUMA 76,069 / REF17 10,838 / RGBA literal 1,232,907 / RGB literal 909,948 / INDEX2 override 174,763；解码 gpix 对应 INDEX165,965 / DIFF52,252 / LUMA46,777 / 0xFE42,232 / 0xFF490,905 / REF17 9,954 / INDEX2 109,847。
- RGB 组模式：编码 GW178,815 / MASK60,276 / COPY_UP25,868 / RUN flush1,743 / all-same组122,257；解码 GW183,633 / RUN4,073 / MASK64,164 / COPY_UP33,758；短尾 RGB 编码794,335/解码797,537；RGBA短尾 same 282,033/283,153、changed 512,302/514,398。
- GH/行：GH put tag0..7 1,839,828 / tag8..13 109,078 / tag14 51,163；GH get 1,868,319 / 129,580 / 54,453；UP选择516,272、LEFT1,483,797；zero-run token(≥4)257、extended≥256 313、small1..3 299；I420 COPY_ROW编584,023/解587,879；YUVA REPEAT行编499,583/解70,693、CONST行编4,158,088/解834,314、coded行编675,577/解688,101。
- gap8：块选择1,788（UP 1,717 / LEFT 71）；gap_get调用6,962（UP4,361 / LEFT）；非零残差12,114；gap writer发射1,788、NULL测长1,615,229；gamma k≥16 编码6/解码10。
- **I420 gap8 隔离**：I420 聚合的 `block_gap8_selected, block_gap8_pred_up/left, gap_get_called, gap_get_pred_up, gap_get_nonzero_residual, row_get_tag15_ext1_inner15_gap8, gap_measure_writer` 全部为 **0**；YUVA 同项全部 >0（对应上列总值）。即动态证明 I420 未走 gap8/gamma gap 路径。
- 两个未命中的命名计数器（如实列出）：`qn_put_zero_len_gt64` 和 `gpix_GRAMMAR_reject`。前者在规范编码器最优 choice 下无法产生长一元零（tag14 使大 u 更便宜；仅 direct unit_internal 对 qn_put(0,255/300) 验证）；后者由负向套件显式断言覆盖（grammar 742 等），动态覆盖只跑了合法流。没有把未命中说成已覆盖。

## 6. 全量实际流（按数据集，实际字节/SHA 对账）

方法：对每项从只读 raw 重跑旧 873 与新 798 编码，比较两者码流逐字节，并与已 tracked 的 actual 记录 SHA/bytes 对账；两实现分别 decode 回 raw 与输入逐字节比较。凡实际流文件当前不在盘上的（见下），明确标为**重建并对账记录 actual SHA/bytes**，不称“读取了实际流文件”。

| 数据集 | 覆盖 | raw 字节 | 编码流字节 | 旧=新逐字节 | 记录核对 | 旧/新 decode raw | 证据 |
|---|---:|---:|---:|---:|---|---:|---|
| RGB24 留出 59（bin data 中实际 QNRG 流） | 59/59 | 1,161,307,146 | QNC2 373,122,995（legacy 373,124,116） | 59/59 且=独立迁移 QNC2 | legacy SHA/bytes/bits 59/59 对 CSV；payload 同源迁移 | 59/59 两实现 | `actual_rgb59.csv`, `actuals_rgb.json` |
| RGBA32 b8 119 | 119/119 | 300,647,760 | 38,428,022 | 119/119 | 重建流 SHA-256+bytes 119/119 = rgba11/comparison.csv `stream_sha256`/`actual_bytes`；实际流文件不在盘上（build-rgba11/streams/b8 缺失） | 119/119 两实现；旧/新输出相同 | `actual_rgba119.csv`, `actuals_rgba.json` |
| YUVA420P 119 | 119/119 | 187,906,340 | 21,851,087 | 119/119 | raw SHA 119/119；重建流 SHA+bytes 119/119 = yuva11/comparison.csv `stream_sha256`/`total_bytes`；实际流目录不在盘上 | 119/119 两实现；旧/新输出相同 | `actual_yuva119.csv`, `actuals_yuva_video.json` |
| round11 新25（r11a00..r11a24）×RGBA/YUVA | 25项 / 50布局行 | 20,731,404 | 928,886 | 50/50 | raw size+SHA 50/50 = r11_items.csv；重建流 SHA+bytes 50/50 = r11_candidates_actual.csv（rgba11_0x24_*, yuva11_0x15_*）；raw 由 newdata11 恢复 | 50/50 两实现；旧/新输出相同 | `actual_r11_25.csv`, `actuals_r11.json` |
| I420 主 306（review-rate8/i420.csv） | **306/306**（无抽样） | 1,993,420,980 | 600,714,542 | **306/306** | 源 CSV 无 payload_bits 列；用参考 `tailTagRow` 字节数推 QNC2 大小（ref−28+H）**306/306** 全等（`actual_csv_postcheck.json`）；本轮未重跑 YUV9 C++ 工具，仅做该元数据推导并重跑旧/新 C99 | **306/306** 两实现；旧/新输出相同 | `actual_i420_306.csv`, `actuals_i420.json`, `actual_csv_postcheck.json` |
| 视频 14（round9_newdata_flags7.csv） | 14/14 | 85,258,800 | 18,207,565 | 14/14 | payload 字节数对 CSV payload_bits 14/14；由 encoded_bytes 推 QNC2 大小（ref−28+H）14/14（`actual_csv_postcheck.json`） | 14/14 两实现；旧/新输出相同 | `actual_video14.csv`, `actuals_yuva_video.json`, `actual_csv_postcheck.json` |

说明：
- RGB 59 的 `.rgb8` 实际文件在 `bin/qoi-next-research/data/round8/actual_rgb8/streams/`；本轮自写 QNRG 解析（头/CRC/payload bits/补零）并用自写 QNC2 外壳迁移，未改文件；旧/新编码字节等于迁移结果。59 项 legacy 元数据（SHA/bytes/payload bits）全部对上 CSV；QNC2 字节总与 review-rate11 `rgb59.json` 的 qnc2_bytes/old_bytes/payload_bits 一致。
- RGBA119/YUVA119 的 `build-rgba11/streams/b8`、`build-yuva11/streams` 当前不存在；因此使用 raw 重建并以 tracked actual 记录 SHA/bytes 全等作为 actual 对账证据。round11 25 的 actual 同样按 tracked `r11_candidates_actual.csv` 记录对账（raw 文件 50/50 实际存在并核对 SHA）。这与“磁盘上读取 actual 流文件”是不同证据等级，本报告明确分开。
- 视频14 的 raw 按 review 既有映射取得（`bin/qoi-next-research/data` 下 `_i420.raw` 索引 + auto 回退），全部 14 个文件实际存在且大小正确。
- I420 306 的 raw 映射/可用性：按 `bin/qoi-next-research/data` 下 `_i420.raw` 全索引与 `auto_cam`→data/round6/raw/auto 回退，306/306 raw 存在且大小等于 `WH+2cwch`（实测覆盖见上表）；未抽样。306 例全部实际跑完（635.5 s），不是抽样外推；源 CSV 无 payload_bits 列，`tailTagRow` 是 YUV9 参考流字节数，独立换算关系与我们的 QNC2 `stream_bytes` 306/306 全等；该换算只证明大小一致，不替代 YUV9 工具重跑。

## 7. 交叉核对（只读）

- **c99ref12 / task-63**：`research/qoi-next/c99ref12/qoi_next.h` 与本轮 798 被验证副本 SHA 相同、cmp 相同。将 c99ref12 头另存 ignored `build/final` 独立严格编译（0 警告）并重跑 fuzz2525/crafted2432/negative14597，全 0 fail。`c99ref12` 自己日志的 `yuva ref stats vs csv` FAIL 经独立定位为**测试夹具键名误配**：其 `vs_keys` 使用 CSV 列 `legacy_left_blocks`/`legacy_up_blocks`，而 `yuva11_tool_ref --stats` 输出键名为 `left_blocks`/`up_blocks`；实跑 real_icon_answer 其余统计逐项与 CSV 相符（例如 coded_rows288, full_blocks1440, zero_run_blocks595, gap8_blocks571, gap8_up_blocks232, gap8_nonzero_samples1572；left_blocks119/up_blocks155 正对应 CSV legacy_left_blocks119/legacy_up_blocks155）。这不是 798 码流/解码语义错误；只影响诊断 stats 的 CLI 键名适配兼容性。已告 lead 与 c99ref12；其修复映射后 119/119 通过（见其 `summary_yuva_fixed.json`/`harness_yuva_fixed.log`，本报告未把其修复日志当独立证据，独立证据是本轮 119 全量对拍）。
- **alpha-rgba12（task-65，只读）**：其关键数字与本轮读取的实际 CSV 一致：r11a10 b8=1,672 B（QOI 1,588，+84 B，SHA `824451ce...`）；r11a23 b8=798 B（QOI 701，+97 B，SHA `0143c8a8...`）；本轮 R11 实际流核对也覆盖了这两项（50/50，记录 SHA 对账）。其逐块/逐 opcode 分析未由本轮重跑，仅交叉核对汇总数字。
- **alpha-yuva12（task-66，只读）**：其关键数字 r11a12 yuva 0x15=11,496 B（SHA `67c806e0...`）与 tracked actual/本轮 R11 实际流对拍一致；其 14 项归因/二进制 alpha 9胜1负/14项 gap8 块合计 11,553 等为只读观察，未由本轮重跑。其结论“r11a12 非单一机制、不建议新增专码、需真正新留出”与 lead 边界一致。
- **stream12（task-68，只读）**：其为 C++14 工程层独立实现，不属本轮 C99 798 差分对象；本轮未复跑其流式/固定历史测试。只读其最终 `REPORT.md`/`results/summary.json`：unit 2594 checks/0 fail；YUVA 119 实际流 encoder staged/replay 119/119 逐字节等于参考，119×9 chunk×2 输出模式解码全过（2849 checks）；I420 320 实际流 encoder staged/replay 320/320 逐字节，320 整块 feed 两输出模式 320/320 过（3936+4864 checks）；I420 full chunk/负向仅在 30 项分层实际子集（含全部14视频，740 checks）通过，其报告诚实不把30项写成320；其实际 raw/码流 totals 与本轮独立实际流对账同量级且合并口径一致（YUVA raw 187,906,340 B / 参考21,851,087 B；I420 320 raw 2,078,679,780 B / 参考618,922,107 B）。以上为只读交叉观察，不替代本轮独立证据；无 RGBA/RGB 流式、无性能结论、C++14 固定历史/workspace/增量 CRC 提交不在 C99 验证范围。
- **spec12（qnc2-spec12，只读审阅）**：用旧/新两 C 驱动独立解码其 WORKED_EXAMPLES A–E 与附加 W=15,H=1 短尾 gap8 向量（`514e4332150f01fec3ff0f70800304407fdd7c`）：全部 ret=0、raw 全等；两规范编码器从 raw 重编码均逐字节等于所列 hex（results/spec12_examples_check.json）。已回 spec12 三处措辞精确化（NULL参数不清 d、RUN token 10bit 非每组10bit、hint 更新说明统一）；未发现解码歧义或与代码相反规则；未改其目录。规范未作产品冻结/不是本报告验收替代。

## 8. 风险、限制与未确认

1. **证据等级**：RGBA/YUVA 119 与 round11 25 的 actual 流文件不在盘上；本报告是 raw 重建并匹配 tracked actual SHA/bytes，而非读取 actual 文件。若 tracked SHA 记录有误，此对账不能发现；但记录与 review-round11 汇总数字吻合且本轮独立重建逐字节一致。RGB59 是实际文件迁移，I420306/视频14 是 raw 重建并与 payload bits 元数据对账。
2. **第二实现独立性边界**：旧 873 与 798 共享大部分代码谱系（798 由 873 简化而来）；本报告用独立 Python 位流构造器/期望/负向变异补足，但未从零重写四布局独立 C 实现，也未在本轮重跑 RGB8/YUV9/RGBA11/YUVA11 C++ 参考工具做第三实现。RGB59 legacy meta 与记录对账；旧873 的既有参考证据见 review-rate11/round11-verify（只读）。
3. **内部测试前置条件**：`unit_internal.c` 直接调用 static 函数（qn_grow/qn_put/qn_gap/qn_gamma_*），不是公共 API；它验证了位写器对 300-bit 零填充的鲁棒性与扩容溢出保护，但不等同于公共 API 能产生所有内部调用模式。`qn_put` 未来若新增非零字段 >63 bit 的调用会有 UB 风险（当前调用点最大 40 bit）；`qn_grow` 溢出保护是 798 改进而非与旧873的等价点（旧实现该极端输入会溢出/挂起，本轮不将其作为差异）。
4. **未覆盖/未做**：没有新通用压缩机制（packed/hybrid）实现验证；4:4:4/4:2:2/NV12 未实现不测；没有 SIMD/CUDA/性能/吞吐结论；没有新增自然透明素材验证（newdata12 为独立任务，未冒充）；stream12 流式固定历史/C++14 workspace/增量 CRC commit 为独立工程，不在 C99 差分对象；spec12 规范及最终产品冻结由 lead/用户决定。
5. **两个未命中动态计数器**如实列于 §5：长零填充 >64 由 unit_internal 直接验证；gpix 语法拒绝由负向套件验证错误码而非动态计数器；不是遗漏差异。
6. **设计集性质**：119（45+74）与 round11 25 都是设计集，样本选择/结果不能当自然透明总体结论；本报告只回答等价性，不作压缩率或普适性结论。

## 9. 复现（WSL/Linux，工作树根）

```sh
# ① 构建旧873/新798/final 独立 driver（或见 build/*）
B=bin/qoi-next-research/round12-verify/build
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I$B/new -c research/qoi-next/round12-verify/compile_probe.c -o $B/new/compile_probe.o
for v in old new final; do gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -I$B/$v research/qoi-next/round12-verify/diff_driver.c -o $B/cli798_$v; done
# ② 主套件（普通构建）
python3 research/qoi-next/round12-verify/test_diff.py
python3 research/qoi-next/round12-verify/test_crafted.py
python3 research/qoi-next/round12-verify/test_negative.py
python3 research/qoi-next/round12-verify/test_actuals.py rgb rgba yuva r11 i420 video   # 全量实际流；见 actuals_*.json
python3 research/qoi-next/round12-verify/collect_coverage.py   # 需先按 make_instr.py 生成并编译 cli798_instr
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I$B/new research/qoi-next/round12-verify/unit_internal.c -o $B/unit798 && $B/unit798
for v in old new; do gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I$B/$v research/qoi-next/round12-verify/failalloc.c -o $B/failalloc_$v && $B/failalloc_$v; done
# ③ ASan/UBSan 示例
gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -I$B/new research/qoi-next/round12-verify/diff_driver.c -o $B/cli798_new_asan
QN_VERIFY_NEW=cli798_new_asan QN_VERIFY_TAG=_asan ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 python3 research/qoi-next/round12-verify/test_diff.py --target cli798_new_asan --tag _asan
# 注：final 只需 -I$B/final；results/*.json 记录每次具体 target_exe
```

主要产物：`results/{fuzz_diff,crafted_diff,negative_diff,coverage,actuals_*}.json` 与 `*.csv`；构建/临时流/二进制只在 ignored `bin/qoi-next-research/round12-verify/`。本次未 stage/commit，未改其他 agent scope。
