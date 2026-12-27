# c99ref12 REPORT：C99 整图参考核心吸收 798 行简化版并全量互操作复核

- 树 / 任务：`tree-12baf26830d48f66`，`c99-simplify12`，共享 `task-63`。
- 分支基线：用户第十一轮提交 `c7fd824`；候选来自 `review-rate11/qoi_next.h`（用户 873→798 简化）。
- 目录：`research/qoi-next/c99ref12/`（正式交付，只跟踪源码/规范/报告/小 CSV/JSON/日志）；所有构建物、原始流临时文件、只读参考工具编译物在 ignored `bin/qoi-next-research/build-c99ref12/`。未修改旧目录，未 `git add`/`git commit`。

## 1. 结论

**通过。** 798 行候选相对 c99ref11 的 873 行版，在全部实际执行的编解码、实际流 SHA/bytes 核对、负向/边界及与 873 基线的双向逐字节对拍中零失败（`results/summary.json`：`failures: 0`）。静态四项简化复核未发现语义差异（详见 [DIFF_REVIEW.md](DIFF_REVIEW.md)）。

| 项目 | 实测结果 | 证据 |
|---|---|---|
| 候选 SHA-256 | `D8D2A97724BED62775BA1F0EAEF21D774EA16F4607E8B00CB4CD72905BAB84F0`（36,425 B，与 review-rate11 相同） | [qoi_next.h](qoi_next.h)、`results/diff_audit.json` |
| 原 873 基线 SHA-256 | `88ECA7A0AC320258E31383DC08B931F3893864E5F28B4C51C17881B6B00342B8`（39,612 B，c99ref11） | ignored `build-c99ref12/baseline873/`、`results/diff_audit.json` |
| 原计行 | **798** counted / **852** physical；预算 800，余 2；模块 29/66/270/303/130；`qnref.c` 117 不计 | [results/line_count.txt](results/line_count.txt) |
| 严格 C99 | `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror`：退出 0，stderr 0 B（GCC 16.2.1） | [results/compile_strict.txt](results/compile_strict.txt) |
| simplify.patch | `git apply --check` 通过；应用到基线副本后（仅 Windows autocrlf 致 CRLF，LF 规范化）与候选 `cmp`/SHA 完全一致 | [results/diff_audit.json](results/diff_audit.json)、[results/simplify.patch](results/simplify.patch) |
| 差异统计 | 17 hunk，99 插入 / 170 删除；hunk 头与 simplify.patch 一致 | [results/diff_audit.txt](results/diff_audit.txt)、[results/diff_c99ref11_to_c99ref12.patch](results/diff_c99ref11_to_c99ref12.patch) |
| 正式 layoutflags | 仅 `0x00` RGB24、`0x01` I420(flags7)、`0x24` RGBA32(b=8)、`0x15` YUVA420P(ROW RUN+gap8)；代码表 `{0x00,0x24,0x01,0x15}`，0x04/0x05/0x0D/0x1C/0x2C 等一律 `ERR_FLAGS` | `results/diff_audit.json`、negative flags 252/252 + api 15/15 |
| 保留的校验 | 17 个 `QOI_NEXT_*` 错误码出现次数与基线逐项相同；Alpha/tab2/hint/INDEX2/REF17/0xFE/0xFF/gap8 标记未删 | [DIFF_REVIEW.md](DIFF_REVIEW.md)、`results/diff_audit.json` |
| 全量自测 | synthetic 470、palette 6、gap8 10、negative 全套、RGB 59、RGBA119、YUVA119、新25×2布局、I420 306、视频14：**0 FAIL** | [results/summary.json](results/summary.json)、[results/test_stdout.txt](results/test_stdout.txt) |
| 873 双向对拍 | 1,153 个用例：candidate 编码 == 873 编码、873 解码 candidate 流回 raw、candidate 解码 873 流回 raw 均逐字节相等（1153/1153/1153） | `summary.json` → `cross873` |
| 负向双基线 | 229 次 decode 状态全部与 873 相同、15 个成功输出字节相同；282 次 header 解析全部相同 | `summary.json` → `negative_dual873`、`results/diff_audit` 对应测试 |
| ASan+UBSan | palette6+gap8 10+negative+synthetic470 全过，exit 0，无 sanitizer 报告，0 failures | [results/sanitizer.json](results/sanitizer.json) |

## 2. 测试覆盖（全部为实际执行，非估算）

最终 `summary.json` 来自修复后 harness 的 fresh 运行：final 二进制、每组独立 tmp；base（synthetic/palette/gap8/negative）、rgb、alpha、new 四组并行，I420 306 行切 8 个连续切片并行后合并（切片 `0:39,39:78,78:116,116:154,154:192,192:230,230:268,268:306`，CSV 行序与 `review-rate8/i420.csv` 完全一致）。所有工作进程 rc=0。运行记录 `started 2026-12-27T23:19:03+0800 / finished 2026-12-27T23:30:02+0800`。这是测试墙钟记录，不作性能结论。

| 测试集 | 实际覆盖 | 实际结果 |
|---|---|---|
| 合成（全部四种布局） | 470/470（rgb 118、rgba 118、i420 118、yuva 116；含 1×1/7×5/8×8/16×16、65536 宽边界、HIST 49152 字节行边界） | roundtrip 470/470；与独立参考（rgb8_cli / rgba11_tool / yuv9_tool / yuva11_tool）逐字节 470/470；总 `bytes_total` 551,514 B；873 对拍 470/470 |
| RGBA 调色板专项 | 6/6（8×8,16×16,33×17,64×24,127×5,128×32） | encode_equal 6/6，roundtrip 6/6；触发 INDEX2 2015、INDEX 1495、MASK 709、GW8 178；873 对拍 6/6 |
| gap8 专项 | 10/10（32×3 … 512×3，含 65、127、129、257 等奇数宽） | encode_equal 10/10，roundtrip 10/10；参考统计 gap8_blocks 840（full 832/tail 8/left 438/up 402/nonzero samples 1454）；873 对拍 10/10 |
| 负向/边界/截断/CRC/补零/outfmt/API | 全量 negative 脚本 | 截断前缀 139/139 拒绝；bad_magic 1；legacy 7；flags 252；ULEB 10；CRC 5；trailing 10；padding 19；crafted_ok 9 / crafted_rejects 30；mismatch_outfmt 4；api_ok 15/15；RGBA INDEX2 拒 2；非法字面量 0xF0..0xFD 14 拒。与 873 双基线见上 |
| RGB 留出 59 | 59/59（不是抽样；`QN_RGB_SAMPLE=0`） | decode_ok 59、encode_equal 59、ref_meta_ok 59、c99_cpp_decode_ok 59；old QNRG bytes 373,124,116 → QNC2 373,122,995 B；payload bits 2,984,977,607；实际 `.rgb8` 流文件来自 `data/round8/actual_rgb8/streams` |
| RGBA 119（old45 + round10 74）实际记录流 | 119/119（`profile=b8`） | raw_available 119；sha_ok 119（对 `rgba11/results/comparison.csv` 记录 `stream_sha256`/`actual_bytes`）；header_ok 119；参考 RGBA11 编码等字节且记录 SHA 119/119；candidate decode 119/119；参考解码 candidate 流 119/119；总 38,428,022 B；873 对拍 119/119 |
| YUVA 119 实际记录流 | 119/119（0x15 gap8） | raw_available 119、raw_sha_ok 119；sha_ok 119、size_ok 119、header_ok 119、ref_encode_equal 119、ref_encode_recorded_sha_ok 119、ref_meta_ok 119、ref_stats_match 119；candidate decode 119/119、参考解码 candidate 流 119/119；总 21,851,087 B；gap8 总 blocks 454,439（full 452,065 / tail 2,374 / left 181,267 / up 273,172 / nonzero 1,822,857）；873 对拍 119/119 |
| round11 新 25（newdata11 恢复 raw） | RGBA 0x24：25/25；YUVA 0x15：25/25 | raw_available/raw_sha_ok 25；sha_ok、size_ok、header_ok 25；参考 RGBA11/YUVA11 编码与 candidate 等字节且等于 `r11_candidates_actual.csv` 记录 SHA/bytes 25/25；candidate 与参考 decode 回 raw 25/25；RGBA 501,126 B、YUVA 427,760 B；873 对拍两种布局各 25/25 |
| I420 主集 306 | **306/306（全量，不是 31 条抽样）** | raw_available 306、tested 306；c99_encode_stream_equal_ref 306；c99_decode_ref_ok 306；cpp_decode_c99_payload_ok 306；csv_expected_bytes_match 306；old QNY9 bytes 600,720,356 → QNC2 600,714,542 B；payload bits 4,805,683,466；873 对拍 306/306。切片合并后逐 ID 校验顺序 |
| 新视频 14 | 14/14（round9 new video，独立于 306 表；注意这是新视频集，不是新自然透明素材） | raw_available 14、tested 14；c99_encode_stream_equal_ref 14；c99_decode_ref_ok 14；cpp_decode_c99_payload_ok 14；csv_expected_bytes_match 14；old bytes 18,207,831 → QNC2 18,207,565 B；payload bits 145,659,020；873 对拍 14/14 |

### 873 双向对拍明细（`summary.json.cross873`）

| 分组 | cases | encode_equal | 873解码cand流 | cand解码873流 |
|---|---:|---:|---:|---:|
| synthetic rgb / rgba / i420 / yuva | 118 / 118 / 118 / 116 | 全部相等 | 全部相等 | 全部相等 |
| rgba_palette / gap8_extras | 6 / 10 | 全部相等 | 全部相等 | 全部相等 |
| real_rgb | 59 | 59 | 59 | 59 |
| real_rgba_b8 / real_yuva | 119 / 119 | 119 / 119 | 119 / 119 | 119 / 119 |
| round11_new25_rgba / _yuva | 25 / 25 | 25 / 25 | 25 / 25 | 25 / 25 |
| i420_newvideo / i420_i420 | 14 / 306 | 14 / 306 | 14 / 306 | 14 / 306 |
| **合计** | **1,153** | **1,153** | **1,153** | **1,153** |

### 测试数据来源与真实性

- RGBA119 与 YUVA119：`research/qoi-next/rgba11/results/comparison.csv`（取 b8）、`research/qoi-next/yuva11/results/comparison.csv` 中的 `actual_bytes` / `stream_sha256` / `payload_bits`（YUVA 另有 raw_sha、gap8 统计）。**环境事实：ignored `build-rgba11/streams/b8` 与 `build-yuva11/streams` 目前不在磁盘**，因此没有可打开的旧 `.qnc2` 实际文件；本报告把「编码器重建流 SHA/bytes 等于记录值」作为实际流对齐证据，并用同一流做 candidate decode、参考工具 decode 与 873 对拍。不是直接读旧文件解码；报告中不把它说成直接文件回放。
- 新25：raw 由 `newdata11` 恢复到 ignored `build-round11-newdata/raw/<id>/{rgba32,yuva420p}.raw`，先验 raw SHA 对 `round11-newdata/results/r11_items.csv`；实际流记录 SHA/bytes 来自 `r11_candidates_actual.csv`；参考编码器与 candidate 编码均重建到同一 SHA/bytes。
- RGB59：59 个实际 `.rgb8` 文件在 `bin/qoi-next-research/data/round8/actual_rgb8/streams` 可读，脚本直接解析实际文件、迁移 QNRG payload 为 QNC2；raw 在 `data/round8/raw/...`，candidate encode 与迁移流逐字节相等，RGB8 工具解码 candidate 流回 raw。
- I420 306：全部 raw 来自 `bin/qoi-next-research/data/**/*_i420.raw`（auto_cam 回退 `round6/raw/auto`）；对照为 `yuv9_tool`（QNY9 flags7）及 873 基线。新视频 14 的 raw 亦全部可读。
- 所有 `expected_bytes`/`stream_sha256` 是已提交 CSV 的实际值，不是本报告估算；本报告所有通过/失败计数来自最终 fresh 运行的 `summary.json` 与各明细 CSV。

## 3. 实际与估算严格分离

- **实际**：上述所有行数、字节数、SHA、payload bits、gap8/index2/index/ref17 统计、测试覆盖条数、编译输出、sanitizer 结果均为本环境实际运行/读取得到的数值。候选实际输出字节与记录值逐项相等（RGBA/YUVA 119、新25、RGB59、I420 306、视频14）；没有用估计值替代通过判据。
- **估算**：本轮不产出任何压缩率/码长估算、性能/吞吐/延迟结论；未测 SIMD/CUDA、未实现 packed/hybrid 或所谓通用压缩机制。原计划/本轮范围只覆盖四种当前布局；**4:4:4 与 4:2:2 未实现**，本报告不声称覆盖其规范或复杂度。
- 本轮未重跑 b6/b10 支线，也未将 round11 新25或旧119当作自然透明留出素材，不涉及新自然透明素材的来源隔离结论。
- C99 参考层与 C++14 工程层分工未变：C99 仅整图 API + 四种正式布局；固定历史 / workspace / 流式增量 CRC 提交属于 C++14 工程层，本目录未实现也不声称。

## 4. 差量审阅摘要（详见 DIFF_REVIEW）

1. **RGB/RGBA 解码共用输出**：GW/RUN/MASK/COPY/TAIL 前缀与状态更新保持；GW 线性逆变换与前缀累加在模 256 下等价，行首/跨组预测零或上一像素的规则保持；COPY 与 49152 字节行界、RUN 越行、RGBA 尾部 same 与显式码字更新保留。
2. **64 位单写位器 + 扩容溢出保护**：非零字段位宽调用点最大 40 bit、进入时 `have<=7`，移位不越 64；零串只加 `have` 并在同一写器发射；帧尾用同一写器补零；`cap > SIZE_MAX/2` 保护。
3. **gap8 估长/输出共享遍历，I420 不估 gap**：`qn_gap(NULL,u,n)` 位计数与写入顺序逐位等价；`gap8` 为假时 `gl/gu/pred_up` 不影响选路与输出；gap8 语法/范围检查未删。
4. **反向映射共享正向表 + 注释修正**：只保留四个正式 flags；0x0D 仅在“旧非正式”说明出现，宏注释改为 0x15。

### 遗留的细小事实

- 第一次串行运行的 `real_yuva` 出现 119 条 `FAIL yuva ref stats vs csv`：经逐项核对是**测试脚本键名误配**——参考工具输出 `left_blocks/up_blocks`，CSV 列名是 `legacy_left_blocks/legacy_up_blocks`；额外诊断比较误把 CSV 名当工具键取到 -1。该次所有字节/SHA/size/回环/参考解码/873 双向检查均未失败。已修复映射并 fresh 重跑，119/119 的 `ref_stats_match` 为真。日志留档：`results/harness_initial_statsbug.log`（旧失败标签）、`results/harness_yuva_fixed.log`（修复后单独重跑，failures 0）；最终 `summary.json` 是修复后 fresh 运行。
- `c99ref11/FORMAT.md` §2 的 RGB 槽哈希漏写 `11·255=53`；c99ref12/FORMAT 已改为 `(3R+5G+7B+53)&63`（RGBA `qoi_slot` 用 A、hint 键不含 A 的说明保持）。这是文档笔误，不是候选语义差异。
- ASan/UBSan 仅作为边界/UB快速补充：`gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror` 零警告；子集 palette6+gap8 10+negative+synthetic470 全部通过，0 failures；未对全部 306 大图跑 sanitizer。

## 5. 复现与交付物

WSL 在工作树根运行 `bash research/qoi-next/c99ref12/run_all.sh` 可从只读 c99ref11 重建 873 基线、参照工具并串行复跑全量（约需数分钟；不依赖本报告提到的并行合并）。本轮实际最终 `summary.json` 来自上面说明的 fresh 并行分组运行，构建目录里保留各组 summary/日志副本于 ignored `build-c99ref12/fresh_artifacts/`、`fresh_logs/`。

主要文件：

- [qoi_next.h](qoi_next.h)（798 行正式候选，SHA D8D2…）
- [DIFF_REVIEW.md](DIFF_REVIEW.md)、[FORMAT.md](FORMAT.md)（已修正 RGB 槽哈希笔误）
- [count_lines.py](count_lines.py)、[qnref.c](qnref.c)、[run_all.sh](run_all.sh)、[tests/run_tests.py](tests/run_tests.py)
- [results/summary.json](results/summary.json)、[results/line_count.txt](results/line_count.txt)、[results/compile_strict.txt](results/compile_strict.txt)
- [results/diff_audit.json](results/diff_audit.json)、[results/diff_audit.txt](results/diff_audit.txt)、[results/simplify.patch](results/simplify.patch)、[results/diff_c99ref11_to_c99ref12.patch](results/diff_c99ref11_to_c99ref12.patch)
- [results/rgb8_holdout.csv](results/rgb8_holdout.csv)（59）、[results/rgba11_actual.csv](results/rgba11_actual.csv)（119）、[results/yuva11_actual.csv](results/yuva11_actual.csv)（119）、[results/round11_new25_rgba.csv](results/round11_new25_rgba.csv)（25）、[results/round11_new25_yuva.csv](results/round11_new25_yuva.csv)（25）、[results/i420_actual.csv](results/i420_actual.csv)（306）、[results/i420_newvideo.csv](results/i420_newvideo.csv)（14）
- [results/test_stdout.txt](results/test_stdout.txt)、[results/sanitizer.json](results/sanitizer.json)、[results/merge_provenance.json](results/merge_provenance.json)、[results/harness_initial_statsbug.log](results/harness_initial_statsbug.log)、[results/harness_yuva_fixed.log](results/harness_yuva_fixed.log)

**范围重申**：仅 C99 整图四布局；无 4:4:4/4:2:2、无 packed/hybrid、无 SIMD/CUDA、无性能结论；未改旧目录；未 stage/commit。
