# 第十轮独立复核（verify10）报告

范围：共享任务 task-54 / tree tree-c5b3dc507eab6ee3；基线 ac9996f；只写 research/qoi-next/round10-verify/ 与 ignored bin/qoi-next-research/round10-verify/。未 stage/commit。复核器与实现者独立：未读取 review-rate9/alpha.ps1，未复制实现者代码；旧 alpha9_tool 仅用 CLI 作差分/互拒测试（编译到我的 ignored build 目录），不改旧源码。所有 raw/实际流/编译物在 ignored bin；tracked 只有源码、CSV/JSON/日志。

## 0. 结论一览（本轮实际做到/未做到）

| 项目 | 状态 | 证据 |
|---|---|---|
| ① alpha.csv 独立复算（16 数值列 ×45） | **完成，0 mismatch** | results/alpha_recompute.csv；alpha_summary.json |
| ① 上游/旧实际流 SHA 对账 | **225/225** | results/upstream_hash_check.json（QOI/QOY4/QOY3 各45，QNA9 v1 RGBA/YUVA 各45） |
| ② RGBA10 实际 45 流 | **45/45 解析+解码回 raw+重编码逐字节一致+统计一致** | results/verify_rgba10_raw.csv；streams_crosscheck_summary.json |
| ② YUVA10 实际 45 流 | **45/45 解析+解码回 raw+重编码逐字节一致+统计一致** | results/verify_yuva10_raw.csv；streams_crosscheck_summary.json |
| ③ 负向/合成/互拒 | **133/133 通过；旧解码器外部检查 92/92** | results/negative_tests.csv；external_old_decoder_checks.csv |
| ④ I420 flags7 306+14 本轮独立回归 | **未完成（不采用）** | 见 §5；部分 CSV 已隔离为 PARTIAL_INVALID，不计结果 |
| ⑤ container10 QNC2 关键声明 | **部分独立核对**：90 流 framing/CRC/SHA+基线 payload 逐位对比 45/45+总量/纯色/ROW_RUN 差值；ROW_RUN payload 未独立解码，qnc2_test 5931 未复跑 | results/container10_crosscheck.json |
| ⑥ mem10 关键声明 | **仅数据表交叉汇总+流 SHA 核对**（未独立复跑固定内存/堆审计） | results/mem10_crosscheck.json；§7 |

## 1. 独立 oracle 复算 alpha.csv（完成）

源码 `src/verify10_oracle.cpp`（C++20，WSL g++ 16.2.1），仅依据 REVIEW.md 文字 + alpha9/FORMAT.md + yuv9/FORMAT.md 实现。上游 QOI/QOY 实际字节用 third_party/qoi.h、third_party/qoy.h + benchmark/qoy_ref.c、qoypp_bench_image（原版上游库）重算；QNA9 v1 RGBA/YUVA/QNA9 旧流与全部估算变体由我自己的编码器生成。

- **与 bin/qoi-next-research/review-rate9/alpha.csv 逐格对账：45 项 ×16 列 = 720 格，0 mismatch**（qoy4,qoy3,yuva_old,yuva_tail_row,yuva_flags7,a_old_bits,a_tail_row_bits,a_flags7_bits,qoi4,rgba_old,rgba_a8,rgba_a8_delta,rgba_ref22,rgba_hint22,rgba_hint17,rgba_ref17）。
- comparison.csv 交叉核对：qoy4/qoy3/qoi4/yuva_bytes/cand_yuva_a_bits 各 45/45。
- 我的独立重编码流 → comparison.csv 记录的 SHA-256 与长度：QOI 45/45、QOY4 45/45、QOY3 45/45、QNA9 v1 RGBA 45/45、QNA9 v1 YUVA 45/45（225/225）。其中旧 QNA9 RGBA 参考流用旧 alpha9_tool CLI 重建做差分定位；旧 YUVA 流由我的 oracle 直接生成并 SHA 命中。

### 1.1 独立重算的总和与胜平负（与 REVIEW.md 完全一致）

| 列 | 总和 B | 对上游胜/平/负 |
|---|---:|---|
| QOY4 (YUVA 上游实际) | 19,733,097 | — |
| QOY3 | 15,578,710 | — |
| YUVA old (QNA9 v1 flags4 语义实际) | 14,958,975 | 16/0/29 |
| YUVA tail_row (短尾 GH + 整行 COPY，flags5 语义估算) | 14,854,959 | 21/0/24 |
| YUVA flags7 (四平面统一 flags7 估算) | 14,344,293 | 34/0/11 |
| a_old_bits / a_tail_row_bits / a_flags7_bits | 23,087,425 / 22,873,868 / 21,172,341 bit | — |
| QOI RGBA 实际 | 41,229,854 | — |
| RGBA old | 30,924,155 | 38/0/7 |
| RGBA a8 (prev.RGB + 16bit A) | 30,792,862 | 44/0/1 |
| RGBA a8_delta | 30,685,616 | 44/0/1 |
| RGBA ref22 (64槽全表匹配) | 30,782,988 | 45/0/0 |
| RGBA hint22 (单次探测) | 30,796,364 | 44/0/1 |
| **RGBA hint17（RGBA10 候选）** | **30,727,781** | **45/0/0** |
| RGBA ref17 | 30,707,240 | 45/0/0 |

- 最小余量：RGBA hint17 为 r9a18 的 −103 B（588 vs QOI 691）；ref17 最小余量也是 r9a18 103 B。YUVA flags7 只有 11 项输（最大 +6,320 real_icon_family；+5,957 syn_icon_antialiased）。
- r9a25：yuva_old 206,364 → tail_row 190,127 → flags7 129,168；QOY4 201,684（与 REVIEW 一致）。real_icon_family RGBA：a8 10,271、hint17 8,708、QOI 8,937（一致）。
- 估价口径均已注明：tail_row / flags7 / RGBA 各对照为估算（我只算位长，不声称生成过这些消融实际流）；只有旧的 QNA9 v1 RGBA/YUVA 与上游 QOI/QOY 有实际流 SHA。

### 1.2 发现的规范文字与实际流矛盾（重要）

- **alpha9/FORMAT.md §3.1 第65行与 rgba10/FORMAT.md §6.1 第122行**把 GW8_4 残差数据写成 channel-major（“先写完 R-G 的 8 个，再 G、B-G、A”）。但实际 alpha9 v1 编码器/解码器与真实 alpha9 v1 流（经旧 alpha9_tool 重建、SHA 与 comparison 45/45）以及实际 rgba10 流（real_icon_ignore 等第 0 组）都是 **pixel-interleaved**：对 k=0..7，依次写该像素的 R-G(w_r)、G(w_g)、B-G(w_b)、A(w_a)。
- 按 FORMAT 字面 channel-major 解码实际流得到错误像素（real_icon_ignore 第0组 A 重建为 0,0,160,224,223,67,63,63，raw 应为 0,0,0,160,208,16,0,0）；按 pixel-interleaved 读出与 raw 逐像素一致。带宽码顺序 (R-G,G,B-G,A) 与总位数不变，故所有估算/总结数字不受影响，但独立解码器若照 FORMAT 字面写会失败。我已向 lead 报告；建议 rgba10 FORMAT 修正此句并为 alpha9 FORMAT 记勘误。本轮实际流复核按“实际流=pixel-interleaved”解析（即实现者真实位序）。
- 另：alpha9 FORMAT 第85行只列 0xFC/FD 非法，实际 v1 对 0xC0..0xFD 全部非法（rgba10 FORMAT 第17行已补全；本轮旧 alpha9_tool 实测拒绝 v1 尾字节 0xC0，见 §4）。

## 2. 实际新流独立验证（完成）

实现：`src/verify10_codec_independent.hpp`（独立 RGBA10/YUVA10 解码器+编码器）+ `src/verify10_streams.cpp`。位序依据实际流验证结果（见 §1.2）与两份 v2 FORMAT。

### 2.1 RGBA10（QNA9 v2 layout0 flags1）45 条

- 流：bin/qoi-next-research/build-rgba10/streams/rgba10/<id>.qna9v2-rgba；raw：review9.tsv 的 rgba32。
- **45/45**：header magic/version=2/layout=0/flags=1/header_bytes=20/dims/header CRC 通过；长度=20+ceil(payload_bits/8)+12；payload CRC 通过；末字节补零检查通过；解码 consumed==payload_bits；解码输出与 raw 逐字节相等；**独立重编码与真实流逐字节相等**；编码器/解码器统计一致（45/45）。
- 合计 **30,727,781 B**（= REVIEW 的 hint17 估算 = alpha.csv rgba_hint17 45/45 = rgba10 results comparison.csv 45/45）；SHA-256 45/45 与 comparison.csv 一致；相对 QOI RGBA 实际 41,229,854 B：**45 胜 / 0 平 / 0 负**，最小余量 r9a18 103 B，最大 r9a22 1,591,131 B。
- 与 rgba10 results comparison.csv 逐项一致：rgba10_bytes、payload_bits、qoi_ref17、qoi_rgba_literals、qoi_index/diff/luma/rgb、mask/gw8/run/copy_up groups、changed_pixels —— 全部 45/45 无差异（mismatch_count=0）。

### 2.2 YUVA10（QNA9 v2 layout1 flags0x07）45 条

- 流：build-yuva10/streams/<set>/<id>.qna9v2-yuva（manifest.csv 提供 sha256/raw_relpath/size）；raw：yuva420p.raw。
- **45/45**：头/version=2/layout=1/flags=0x07/header_bytes=20/dims/头 CRC；长度与 20+ceil(bits/8)+12；payload CRC；末字节补零；四平面 Y→U→V→A 解码 consumed==payload_bits；解码 raw 逐字节等于 yuva420p.raw；**独立重编码逐字节等于实际流**；编码器/解码器统计一致（按实现者字段定义，含尾/复制行口径）。
- 合计 **14,344,293 B**（= REVIEW flags7 估算 = alpha.csv yuva_flags7 45/45 = comparison.csv v2_bytes 45/45）；manifest stream sha256 45/45、raw sha256 45/45、comparison v2_sha256 45/45。
- 相对 QOY4 实际 19,733,097 B：**34 胜 / 0 平 / 11 负**；最小余量 r9a06 3 B；最大失败 real_icon_family +6,320、syn_icon_antialiased +5,957；最大节省 r8game09 −1,138,202 等。
- 与 yuva10 comparison.csv 逐项一致：v2_bytes、v2_payload_bits、v2_y/u/v/a_bits、row_flags、row_copied_rows、full_blocks、tail_blocks、tail_samples、left_blocks、up_blocks、zero_run_blocks、tag14_blocks、run_short_tags、run_long_tokens、run_tokens256、run_segments、max_run_blocks —— 全部 45/45 无差异（mismatch_count=0）。

### 2.3 统计字段口径说明（不是码流错误）

首轮对比 yuva10 comparison.csv 出现 79 个 counter mismatch；定位为**我对 stats 字段的计数口径不同**，不是实际流/解码/重编码问题（当时 raw_equal/reencoded_equal 已 45/45）。对齐实现者定义后 0 mismatch：
- `full_blocks`：只计**未被整行 COPY 的行**中的完整 16 样本块（复制行不计）；
- `left_blocks` / `up_blocks`：只计完整块（n=16），**不含短尾 GH 块**；我另设 tail_left/tail_up 内部计数；`tag14_blocks` 含短尾；
- `zero_run_blocks` 含由 4-bit `0000` 标签覆盖的短余数块，解码器把它们记作 LEFT tag0 块，故 dec.left_blocks = enc.left_blocks + enc.run_short_tags + tail_left；对齐后 45/45 一致；
- `run_groups` 是 RUN 覆盖的组数（早期我误按 token 数，已修正）。
上述仅诊断 counter 口径差异，已按实现者定义重算并对齐；真实流字节、raw、SHA、胜平负从未受影响。

## 3. 负向/边界/合成测试（results/negative_tests.csv，133/133 通过）

由 `src/verify10_negative.cpp` 用独立编解码器构造/变异；分组计数：vector 6（FORMAT t1/t2/t3 编码十六进制与解码原像全中）、actual_rgba 2、truncation 2（real_icon_ignore 2295 B 与 r9a18 YUVA10 全严格前缀，接受数=0）、header 11、version 8、crc 2、trailing 2、bits 1、padding 3、doc_discrepancy 1、actual_yuva 2、ref17 71、qoi 2、run 3、copyup 1、tail 1、copyup_budget 4、tag14 5、up 1、nested 1、rice 2、synthetic_rgba 1（14 尺寸×8 图案=112 全过）、synthetic_yuva 1（17 尺寸×7 图案=119 全过）。

重点覆盖：
- **版本互拒**：v2 RGBA 解码器对真实 v1 RGBA/YUVA 流 → ERR_VERSION；v2 YUVA 对真实 v1 → ERR_VERSION；layout 互换/错 flags/header_bytes/ magic/width=0 等拒绝；v1 YUVA payload 改 version=2 仍 flags=1 → ERR_FLAGS；把 v1 RGBA 仅改 version=2 重算头 CRC → 可解（仅版本门，载荷是合法 v2；记录为非负例）。
- **旧解码器实测拒绝 v2**（外部 alpha9_tool_ref，92/92 通过，results/external_old_decoder_checks.csv）：45 条 v2 RGBA 全部非零退出、45 条 v2 YUVA 全部非零退出；v1 尾字节 0xC0 流被拒；我构造的合法 v1 RGBA literal 流被接受且 expect true（说明构造器有效）。
- **RGBA REF17**：0xC0..0xDF 全部 64 个 slot 的合法引用（零初始化表→(0,0,0,A)）逐个解码+随后 INDEX 到 hash 槽验证状态更新（64 项）；MASK 中 REF17 后 mask=0 像素继承 prev（5 项）；跨行 REF17→INDEX 状态保持；REF17 截断 ERR_BITS；FORMAT t2 的 h==k 旧槽冲突回落 RGBA literal 且 2×1 编码字节=FORMAT 给出的 SHA 对应十六进制；t1/t3 同样完全一致。
- **非法码字**：v2 尾部 0xE0/0xFD → ERR_QOI_CODE（0xE0..0xFD 全非法；v1 则 0xC0 也非法）；MASK/tail 共用。
- **COPY_UP 预算边界**：W=12288,H=2 构造 raw，编码器实测 copy_up_groups=2、解码=raw、流回环过（4W=49152 合法）；W=12289 在 row1 group0 人工写 111 前缀 → ERR_PREFIX（4W=49156 非法）；y=0 COPY_UP → ERR_PREFIX。
- **RUN 边界**：RGBA RUN count 超过本行剩余完整组 → ERR_RUN；YUVA RUN 覆盖 2 块而只剩 1 完整块+短尾 → ERR_RUN；RUN 跨短尾非法。
- **YUVA 语法**：tag14 escape 后 u=0,1,2,3 全部 ERR_TAG14_CANONICAL（5 项含 u0 另测）；u≥4 escape 有效但帧不完整为非 OK（缺数据拒绝）；首行 UP → ERR_PREFIX；UP 内嵌套 tag15 → ERR_NESTED；Rice k=0 q=256 → ERR_BITS；Rice k=1 u=256 → ERR_BITS。
- **容器**：payload 字节翻转（未修 CRC）→ ERR_PAYLOAD_CRC；头 CRC 翻转 → ERR_HEADER_CRC；头 magic/version/layout/flags/header_bytes → 对应错；payload_bits 减一 → 非 OK；末字节未用高位设置且修 CRC → ERR_PADDING；尾前插 1 B → ERR_TRAILING；全部严格前缀拒绝。
- **合成回环**：RGBA 112 例（14 尺寸含 1×1,2×1,7×3,9×1,15×2,129×2,150×150 ×8 图案：随机、透明隐藏 RGB、alpha 渐变、复制行、小调色板、常量、棋盘、混合）全部 encode→decode==raw、re-encode 流回环、位计数一致；YUVA 119 例（17 尺寸含 1×1,1×2,3×3,15×1,16×1,17×1,30×30,31×2,33×3,47×7,129×5,150×150 ×7 图案）全过；覆盖 row COPY/tag14/UP。

## 4. RGBA10/YUVA10 实际流覆盖精确清单

- 45 项 = legacy15 + round8_alpha 3 + round9_holdout 27（与 alpha9 comparison 同一 45 项，已用过的回归集，不是新留出）。
- RGBA10：45/45 全量验证（不是抽样）。YUVA10：45/45 全量验证（不是抽样）。
- 全部实际流在 ignored build 目录只读引用，未修改。

## 5. I420 flags7 306+14 本轮独立复核：未完成（不采用任何部分结果）

- 本轮尝试了独立 I420（QNY9 v2）解码/重编码器 `src/verify10_i420.cpp`，但在 320 条上 raw_equal=0、reencoded_equal=0（重编码比实际流大 12 B），说明我本轮 I420 封装/raw 映射/编解码存在 bug，结果不可信。按 lead 要求已**终止并隔离**：verify10_i420 job 已 kill；部分 CSV 移至 ignored `bin/qoi-next-research/round10-verify/tmp/invalid-i420/verify_i420_flags7.PARTIAL_INVALID.csv`，二进制删除，并写 results/i420_independent_attempt_STATUS.md 标记无效。
- 因此**本报告不声称独立复核了 306+14 条 I420 flags7 实际流，也不引用该无效尝试的数字**。既有证据仅为第九轮已发布的 round9-verify/REPORT.md（306/306 flags7 严格小于 QOY；14/14 新视频严格胜；600,720,356 B vs 759,204,270 B；18,207,831 B vs 23,635,989 B）——本轮仅转述、未独立重跑。
- 可信旁证（非独立解码）：mem10 的 build-mem10/streams/yuv9 320 条 flags7 流 SHA 与 mem10/results/streams_sha256.csv 320/320 一致，其 matrix_yuv9.csv 320 行 all_ok=1、ref 合计 618,928,187（= 600,720,356+18,207,831）。但这只是对他人结果表的汇总核对，不等同本轮独立复核。

## 6. container10（QNC2）关键声明独立核对（做了一部分）

`src/check_container10.py`（只用 Python 标准库 zlib/hashlib，不调用其 C++）对 90 条实际流（build-container10/streams/<set>/<id>.qnc2-{base,rowrun}；streams.tsv）：

- **90/90** SHA-256 与 streams.tsv 一致，90/90 通过我的独立 QNC2 包络检查：magic QNC2、layoutflags（base=0x05 / rowrun=0x0D）、ULEB128 宽高=清单、全流 CRC32 覆盖 [0,total−4)、长度与清单一致。
- **基线映射**：45/45 QNC2 base 载荷字节（头后到 CRC 前）与 yuva10 实际 QNA9 v2 流载荷字节逐字节相等，且 base_payload_bits=yuva10 payload_bits（45/45）。
- **总量**（实际文件字节求和）：base **14,343,413 B**、rowrun **14,340,714 B**、QNA9 v2 14,344,293 B、QOY4 19,733,097 B，与 container10 summary.txt 一致。
- **ROW_RUN vs base**：逐项实际文件大小比较 **38 小 / 4 平 / 3 大**，合计 −2,699 B；每个差值等于 comparison.csv 的 rowrun_minus_base_bytes（45/45）。相对 QOY4：38 胜 / 7 负。
- **纯色**：ROW_RUN 完整流 `syn_flat_transparent`、`syn_flat_semitransparent` 实际文件均 **26 B**（≤33 B；QOY4 34 B；QNC2 base 分别 127/131 B；QNA9 v2 146/150 B）——与 container10 REPORT 表一致。注意 26 B 仅指 ROW_RUN（0x0D），base 不满足 ≤33 B。
- CRC 翻转尾字节 90/90 被我的 CRC 检查发现；去掉末 1 字节 90/90 被长度/CRC 检查发现。
- **未做**：未独立实现 QNC2 ROWRUN（CONST_RUN/REPEAT_RUN/Elias gamma）解码器/重编码器，故 rowrun 的语义回环、0x0D crafted 负向、流式 chunk 测试未由我独立复核；container10 自测 5931/0 及独立 Python 2342 PASS 仅转述其日志。ROW_RUN 结论按“容器 framing/CRC/实际字节/差值/纯色”已核；“语义无损解码”本轮未独立验证。

## 7. mem10 关键声明（仅交叉核对他人结果表，未独立重跑原型）

`src/check_mem10.py` 对 research/qoi-next/mem10/results 的只读汇总：
- matrix_yuv9.csv：320 行 all_ok=1、expected_match=320、bytes_equal=320、dec_row_ip_eq=320；ref_bytes 合计 **618,928,187**（main 600,720,356 + video 18,207,831）；max stage_peak_row=4,157；
- matrix_yuva10.csv：45 行 all_ok=45、actual_match=45、dec_row_ip_eq=45、actual_bytes 合计 **14,344,293**、max stage_peak_row=1,145；
- boundary.csv：1,330 行，bytes_equal/stats_equal/read_audit_eq/dec_whole_eq/dec_row_ip_eq/dec_owned_eq/ref_decode_eq/all_ok 各 1,330；
- streams_sha256.csv 的 320 条 yuv9_prototype_flags7 流文件 SHA 与 build-mem10/streams/yuv9 实际文件 **320/320** 一致（另 45 yuva10 prototype / 45 actual 未逐一核对 SHA）。
- 关键声明（来自其 REPORT/DESIGN，**转述+有限核对，不是我的实测**）：固定 64 KiB 行窗口（65536 B）跨 Y/U/V/A 复用可行，w=65536 通过；但它同时明确：**严格单遍借用行 push_row 还需要行输出排序暂存最多 67,584 B，另加输出 bit 暂存 65,536 B；不是总内存恒定 64 KiB**。整图编解码零行历史；逐行原位解码用调用方输出行作为历史（解码器自有历史 0）；owned-history 解码需 65,536 B 窗口。“零隐藏堆”我未独立用分配器/valgrind 类工具确认，仅看到其 workspace.csv/core_all_zero 与 current_impl_alloc.csv 自报；本轮未重编译或重跑 mem10_tool，不把其 selftest 26/26、boundary 1330 当作我的独立结果。

## 8. 复核器自身 bug 与修正（均已在最终结果前修掉并复跑）

1. oracle GW8 宽度码集合是 {0,2,3,4,5,6,7,8}，没有 w=1：最初用 bit_length 导致 max u∈{1,2,3} 选错宽度；改为 mx==0?0:max(2,bitw)。
2. oracle RUN 完整组最初 continue 前漏更新 left=域(组末输出像素)；修正后旧 RGBA/YUVA 估算与 SHA 全对。
3. oracle QNA9 头 CRC 最初误 push 成 24B 头（应写 s[16..19]），修正后旧流 SHA 225/225。
4. 曾试验 GW8/MASK 平局取 MASK，实际无影响，已还原 FORMAT 的 gwBits<=maskBits 选 GW8。
5. alpha9 actual v1 GW8 数据顺序：我先按 FORMAT 文字 channel-major 写，与真实旧流/解码器不符；定位为实际流 pixel-interleaved（见 §1.2，FORMAT 文字缺陷），oracle 与独立编解码器按实际流顺序实现后全部字节一致。
6. 独立 codec 统计字段：run_groups 累加、full_blocks 是否计复制行、left/up 是否含短尾、decoder zero_run 与 4-bit zero tag 的口径差异——逐一与实现者定义对齐后 45/45 stats_equal；纯诊断 counter，非码流错误。
7. 负向测试 harness 自身：C++ if/else 括号、把 payload 字节数误当 payload_bits 传给解码器、跨行 crafted 位序少写一位 same=1 / 错位——修正后 133/133；v1 RGBA relabel 为 v2 的预期由 ERR_VERSION 改为 OK（仅版本门是真实语义）。
8. I420 独立复核尝试失败（raw_equal=0/reencode 不等），按 lead 停止并在 §5 明确标记未完成、隔离 CSV；**不影响 ①–③ 的独立结论**。

## 9. 产物与复跑

tracked research/qoi-next/round10-verify/：
- REPORT.md（本文件）及结果CSV/JSON；过程草稿已清理；
- src/verify10_oracle.cpp, src/build_oracle.sh, src/compare_alpha_csv.py, src/alpha_summary.py, src/check_upstream_hashes.py, src/analyze_deltas.py, src/diff_alpha_columns.py, src/gen_old_ref.py, src/qna9_rgba_parser.py, src/probe_rgba10_gw8_order.py, src/locate_bit_diff.py, src/inspect_*.py（差分诊断）；
- src/verify10_codec_independent.hpp, src/verify10_streams.cpp, src/build_streams.sh, src/verify_streams_crosscheck.py；
- src/verify10_negative.cpp, src/build_negative.sh, src/run_negative.sh, src/external_old_reject.py；
- src/check_container10.py, src/check_mem10.py；
- src/gen_i420_manifest.py, src/verify10_i420.cpp, src/run_i420.sh（未完成尝试，结果不采用）；
- results/alpha_recompute.csv（含 bits_* 附加列）、alpha_summary.json、upstream_hash_check.json、verify_rgba10_raw.csv、verify_yuva10_raw.csv、streams_crosscheck_summary.json、negative_tests.csv、external_old_decoder_checks.csv、container10_crosscheck.json、mem10_crosscheck.json、i420_manifest.tsv、i420_independent_attempt_STATUS.md。

ignored bin/qoi-next-research/round10-verify/：build/（verify10_oracle, verify10_streams, verify10_negative, alpha9_tool_ref 及对象）、streams-old/（我的 oracle 生成的 QNA9 v1 参考流 90 条）、ref-alpha9-rgba/（旧 alpha9_tool 参考 RGBA 45 条）、tmp/（crafted v1/v2 样例、invalid-i420 隔离 CSV）、日志。

复跑（WSL，工作树根）：`bash research/qoi-next/round10-verify/src/build_oracle.sh && bin/qoi-next-research/round10-verify/build/verify10_oracle --items bin/qoi-next-research/build-alpha9/review9.tsv --out-csv research/qoi-next/round10-verify/results/alpha_recompute.csv --stream-dir bin/qoi-next-research/round10-verify/streams-old`；`python research/qoi-next/round10-verify/src/check_upstream_hashes.py`；`python research/qoi-next/round10-verify/src/compare_alpha_csv.py`；`bash research/qoi-next/round10-verify/src/build_streams.sh`；`verify10_streams --mode rgba10 ...` / `--mode yuva10 ...`（参数见 §2 与 PROGRESS）；`python research/qoi-next/round10-verify/src/verify_streams_crosscheck.py`；`bash research/qoi-next/round10-verify/src/run_negative.sh`；`python3 research/qoi-next/round10-verify/src/external_old_reject.py`；`python research/qoi-next/round10-verify/src/check_container10.py`；`python research/qoi-next/round10-verify/src/check_mem10.py`。

声明：本轮未做任何性能/SIMD/CUDA 结论；报告用匿名 id；估算与实测严格区分；未改 review-rate9、旧源码或其他 agent 目录；未 stage/commit。
