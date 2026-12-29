# c99ref14 REPORT：八布局 799 计行正式参考候选与 copy799 全量回归复核（verify14 补测后）

- 任务：第十四轮参考/规范工作流 `ref14`；工作树 `feat-qoi-next`，基线提交 `c339740`；日期 2026-12-28/29（Asia/Shanghai）。
- 写入范围：仅 `research/qoi-next/c99ref14/`、`research/qoi-next/qnc2-spec14/` 与 ignored `bin/qoi-next-research/ref14/`、`bin/qoi-next-research/build-ref14/`。未改 `c99ref12/`、`copy799/`、`geom13/`、`qnc2-spec12/` 等旧目录；未改顶层 PLAN/README/docs；未 `git add`/`commit`/`stage`。
- 口径：所有“通过/失败数、字节、SHA、计行、页数”均为本环境实际运行/读取结果；本轮 **不做性能计时**，不把字节节省写成速度结论。真实大流回归为上一段全量实测记录（本次补测未改 `qoi_next.h`，候选 SHA 不变，故未重跑 646+646 条大实流；已复核 CSV 行数与结果摘要）；本段重跑全部 C 测试（含 sanitizer/新增 failalloc）、`check_examples.py`、`crosscheck_ref.py` 与规范 PDF 校验。

## 0. 本段修正（verify14 复核后）与正式状态

- **正式状态（按用户 review-rate13）**：copy799 短 RUN→COPY_UP 编码选择 E 已正式采纳；**`c99ref14` 为八布局正式参考候选**（799 counted / 848 physical，800 计行预算，余 1）；**`c99ref12`（798 counted / 852 physical）为历史四布局基线**；**最终 Alpha 载荷尚未作产品冻结**（YUVA Alpha 仍为全分辨率最后平面 plain 定义，优化载荷未冻结）。`copy799` 当前计行 **799 counted / 854 physical**（模块 29/66/274/303/127），review-rate13 proto 799/847，二者与 `c99ref14` 的 799/848 仅物理行数/注释不同。
- 补测 1（分配失败）：新增 [tests/failalloc.c](tests/failalloc.c)（仅对 header 内 `malloc/realloc` 注入失败）并纳入 `run_all.sh`；8 格式 × 3 尺寸共 24 例，**346 checks / 0 failures**，O2 与 ASan/UBSan 均通过。
- 补测 2（flags 解码入口/ERR_UNSUPPORTED）：[tests/negative14.c](tests/negative14.c) 新增 `decode_flags` 组 775 checks：256 个 flags 经 `qoi_next_decode` 入口，接受 8 个（7 B 头后走到长度检查→`ERR_TRUNCATED`），其余 248 个→`ERR_FLAGS`，旧 `0x04/0x05/0x0D/0x1C/0x2C` 仍拒绝，失败时 `out=NULL` 且描述符清零，**完整参考任何情况下不返回 `ERR_UNSUPPORTED`**（枚举值保留且与 `ERR_FLAGS` 不同）。negative14 总计由 3,717 增至 **4,498 checks / 0 failures**；ASan/UBSan 在修正测试辅助 `bp()` 的移位保护后通过（原始 negative14 sanitizer 曾 `exit=1`，见上条勘误与 §4.4）。
- 补测 3（规范）：`qnc2-spec14` §6 表 `RGBA32_1x1_INDEX0` 缺失的一个 `00` 已修正（13 B `51 4E 43 32 24 01 01 00 00 90 DC 59 0E`）；状态段补回“最终 Alpha 载荷尚未作产品冻结”，并写明 `c99ref14` 正式参考候选/`c99ref12` 历史基线。重建 HTML/PDF 仍 **2 页 A4**，新哈希 MD `13bb1a9b…8e41`、HTML `8894b3d7…a0df`、PDF `ce2e0cd9…e650`；`validate_pdf.py` 新增“§6 Markdown 表 11/11 独立解码并与 `examples.json` 对账”，全部校验通过（详见 [qnc2-spec14/REPORT.md](../qnc2-spec14/REPORT.md)）。
- 未做/未同步：`research/qoi-next/stream13` 工程层本轮不更新（scope 外），仍为旧四布局/flags 集合与 RUN-only 编码，**未**同步 copy799 E 与八布局流式编码/黄金 SHA；列为下一轮工作。真实新四布局原生采集流仍为 0（仅实际素材派生覆盖）。
- **ref15 勘误（2026-12-29）**：`results/negative14_sanitizer.txt` 原始提交实际为 `exit=1`（UBSan：`research/qoi-next/c99ref14/tests/negative14.c:63:47: runtime error: shift exponent 32 is too large for 32-bit type 'unsigned int'`），与本节/§4.4 原先“三套均 exit=0”的表述不符。原因是测试辅助 `bp()` 对 `uint32_t v` 右移 `i` 位时未在 `i>=32` 短路，`copyup_policy` 530/537 行需要写 256/64 个零，`i=32` 触发 UBSan。已按 `bin/qoi-next-research/review-rate14/negative14.patch` 在 [tests/negative14.c](tests/negative14.c) 第 63 行加 `i < 32 &&`（不改 `qoi_next.h`，候选仍 799 counted；测试文件 SHA `62de4b98…5705c`）。原始失败日志原样保留为 [results/negative14_sanitizer_initial_exit1.txt](results/negative14_sanitizer_initial_exit1.txt)（137 B，SHA `aa107c94bd9b983ecd08934ae7a5c93b02b064fb4954c1f7adeea483a175a4cc`）；`run_all.sh` 遇非零退出会在日志写入 `exit=<rc>` 并 `exit 1`，不会掩盖失败。随后以原 ASan/UBSan 参数 fresh 重跑（`QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh`，rc=0）：geom13 10,592/0、negative14 4,498/0、failalloc 346/0 均 `exit=0`、无 sanitizer/泄漏报告，[results/negative14_sanitizer.txt](results/negative14_sanitizer.txt) 已刷新为 `SUMMARY checks=4498 failures=0` + `exit=0`。
- **替代关系**：`research/qoi-next/c99ref15`（800 counted / 850 physical，SHA-256 `18cbf01be6021396558c3ecb756147f65ef03cca50276882e0f1b57c9dbbc295`）以本目录 `qoi_next.h` 为来源，加入 32 项 `static const` 只读 CRC 表并简化容器写入（`qn_raw` 移除、ULEB/固定头/CRC 尾改走 `qn_put`/预留空间），线格式、flags 与语法不变，是新的只读 CRC 参考候选。本目录保留为历史 799 计行参考，已由 c99ref15 替代（二者同一线格式，`c99ref14` 的线格式/测试结论继续有效）。

## 1. 结论

**通过（含 ref15 勘误）。** 候选 `qoi_next.h` 在 800 计行预算内实现八布局，保留并正式采纳 copy799 RGBA 短段 COPY_UP 编码选择，未新增解码操作码；解码器同时接受 RUN 与 COPY_UP 两种合法表示。旧四布局 646 条实流全量、按素材派生的新四布局 646 条、geom13 原 10,592 项检查、扩展负向/策略/API 4,498 项与分配失败注入 346 项全部零失败；ASan/UBSan 三套 C 测试在修正测试辅助 `bp()` 的越界移位后退出 0（初始 `negative14_sanitizer.txt` 曾 `exit=1`，原始日志保留，见 §0 勘误）；八布局/旧四布局 flags 跨版本规则通过；规范经修正后为 2 页 A4。

| 项目 | 实际结果 | 证据 |
|---|---|---|
| 候选 `qoi_next.h` | 35,892 B；SHA-256 `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f`（本段未改） | [qoi_next.h](qoi_next.h)、[PROVENANCE.json](PROVENANCE.json) |
| 来源 | review-rate13/proto `qoi_next.h`（35,847 B，SHA `c514d01a…92f5`）+ copy799 `qoi_next.h`（SHA `5dbf37e7…1eb94`）；code 行不变，仅头注释更新 | [candidate_from_review13_proto.patch](results/candidate_from_review13_proto.patch) |
| 计行 | **799 counted / 848 physical**，预算 800，余 1；模块 api/bit+crc/RGB+RGBA/planar/container = **35/62/274/305/123**；`qnref.c` CLI 不计；copy799 为 799/854、c99ref12 为 798/852、review13 proto 为 799/847 | [results/line_count.txt](results/line_count.txt)、[results/line_count_copy799.txt](results/line_count_copy799.txt) |
| 严格 C99 | `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` rc=0，stderr 0 B（候选 CLI/两个 C 测试/derive/failalloc 全部 rc=0） | [results/compile_candidate_qnref.txt](results/compile_candidate_qnref.txt) |
| C 自测 | geom13 复用 **10,592/10,592**；negative14 **4,498/4,498**（含 decode_flags 775）；failalloc **346/346**；失败 0 | 下文 §4–§5 |
| ASan+UBSan | geom13 10,592、negative14 4,498、failalloc 346 三套在修复测试越界移位后 fresh 复跑均 exit=0，无 sanitizer/泄漏报告；初始 negative14 sanitizer 曾 exit=1（原始日志保留为 [negative14_sanitizer_initial_exit1.txt](results/negative14_sanitizer_initial_exit1.txt)，见 §0 勘误）；未对真实大图/CLI 跑 sanitizer | [geom13_reuse_sanitizer.txt](results/geom13_reuse_sanitizer.txt)、[negative14_sanitizer.txt](results/negative14_sanitizer.txt)、[failalloc_sanitizer.txt](results/failalloc_sanitizer.txt) |
| 旧四布局实流 | **646/646**：RGB59、RGBA148、I420306、video14、YUVA119；字节/回环/双向解码零失败（上一段全量实测记录保留；本段未重跑） | [real_summary.json](results/real_summary.json) |
| 新四布局 | 复用 geom13 10,592 项合成检查；另 **646/646** 条实际素材派生 raw 回环（**不是原生新布局实拍流**；上一段全量实测记录保留；本段未重跑） | [real_summary.json](results/real_summary.json) |
| flags 跨版本 | 候选精确接受 8 个；c99ref12 与 copy799 各精确接受旧 4 个并拒绝新 4 个；历史 flags 全拒；解码入口 256 flags 分类与永不 `ERR_UNSUPPORTED` 已显式断言 | [flags_cross.json](results/flags_cross.json)、[negative14_stdout.txt](results/negative14_stdout.txt) |
| 规范 | `qnc2-spec14` 2 页 A4 PDF，873,194 B；SHA `ce2e0cd9…e650`；15/15 `examples.json`、**11/11 §6 表**独立解码、896+12 参考交叉、460 code span 全在 PDF；MD `13bb1a9b…8e41` | [qnc2-spec14/REPORT.md](../qnc2-spec14/REPORT.md) |

## 2. 候选来源、补丁与差异审计

- [PROVENANCE.json](PROVENANCE.json) 记录源与候选 SHA、字节、计行模块、`qnref.c` SHA 及补丁验证。
- 来源 SHA：
  - `bin/qoi-next-research/review-rate13/proto/qoi_next.h`：`c514d01a12b5ee269de2ab052b164ffe2bb46aa13ba9c403ba757b740a6692f5`（35,847 B；799 counted / 847 physical）。
  - `research/qoi-next/copy799/qoi_next.h`：`5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94`（799 counted / 854 physical，旧四布局 RUN 选择版）。
  - `research/qoi-next/geom13/proto/qoi_next.h`：`865ce9547e0f3b318c4252536ae83674a49c2b30afecc78db43f3a906555fab9`。
  - `research/qoi-next/c99ref12/qoi_next.h`（旧 798 基线）：`d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0`（798 counted / 852 physical）。
- 候选相对 review-rate13 proto 的改动仅是文件头注释文字（说明正式八布局候选、保留来源与 flags 表），代码行逐一相同：去注释后的非空代码行列表相等（`comment_stripped_code_identical: true`，代码 SHA-256 `d219f1605abc7c5a2151b24bc10757a3703715e988760851ff52378dd2c664c7`）。因此行为与 review-rate13 已测得的 799 合并版一致，同时 800 预算与模块计行不变。本段未改 `qoi_next.h`。
- 补丁 [candidate_from_review13_proto.patch](results/candidate_from_review13_proto.patch)（SHA-256 `3446b48af298881dd4272c5644df4d7e7ab9ca20e1c0c9cd9db01fbcbecbe8c0`）在 Linux 原生 `/tmp` 用 `patch -p1 --batch` 实际应用到源文件副本后，与候选用 `cmp` 逐字节一致（`patch_apply_verified: true`；在 `/mnt/e` 直接 patch 会因 drvfs 权限设置失败，故验证副本放在 /tmp）。
- 解码器接受两种表示：`negative14.c` 的 `copyup_policy` 组对同一 RGB/RGBA raw 构造 RUN 与 COPY_UP 两种语法合法流，均解码回原字节；编码器则按 copy799 E 只对 RGBA 挂起段 `L∈{1,2,3} ∧ all_up` 写 3L bit 的 L 个 COPY_UP，其余 RUN。1/2/3 组 COPY_UP 与 4 组 RUN、256 组先 flush 后剩余 1/2 组 COPY_UP 均由逐字节期望流核对（见 §4.2）。
- 未新增解码操作码：源码 diff 仅注释；解码函数 `qn_rgb_get`、`qn_gpix`、`qn_yuv_get` 与 §1–§5 语法均来自 review-rate13 合并版/copy799，后者未增加操作码（copy799 只改编码策略与等价的 flags 查表）。本候选未改码字、状态、容器/CRC/补零规则。

## 3. 旧四布局实流全量回归（上一段实际执行，本段未重跑）

驱动：[tests/run_real_tests.py](tests/run_real_tests.py)。每个 item 都执行：候选编码；与原实现（c99ref12 或 copy799）同 raw 编码并逐字节比较；候选解码候选流；候选解码原实现流；原实现解码候选流；逐项比较 raw。全部结果为实际运行计数，未抽样（RGB 的 `QN_RGB_SAMPLE` 未使用，I420 无 stride/limit 抽样）。**本段补测未改候选头（SHA 仍 `fb08f733…`），故未重跑以下 646+646 条实流**；已复核 `real_summary.json` 与 CSV 行数（59/148/306/14/119 与派生 59/148/320/119），明细保留。

| 布局/条目 | 实际测试 | 关键逐项结果 | 总字节（候选 QNC2） | 明细 |
|---|---:|---|---:|---|
| RGB24：RGB59 实际 `.rgb8`/raw | 59/59 | old_stream_meta 59/59；迁移 QNRG→QNC2 与候选输出 59/59；候选=c99ref12 59/59；候选解码候选/参考流 59/59；c99ref12 解候选流 59/59 | 373,122,995 | [real_rgb.csv](results/real_rgb.csv) |
| RGBA32：copy799 actual_148（144+4，含 r11a10） | 148/148 | raw SHA 148/148；候选=copy799 148/148；候选 SHA/bytes=记录值 148/148；候选解候选/copy799流 148/148；copy799解候选流 148/148；`r11a10` 保留为 1,625 B（QOI 1,588 B，未删除） | 40,251,951 | [real_rgba148.csv](results/real_rgba148.csv) |
| I420：review-rate8 主集 306 | 306/306 | 候选=c99ref12 306/306；三种解码方向（候选解候选、候选解参考、c99ref12解候选）306/306 | 600,714,542 | [real_i420_306.csv](results/real_i420_306.csv) |
| I420：round9 新视频 14（与 306 分列） | 14/14 | 同上 14/14；payload bits 合计 145,659,020 | 18,207,565 | [real_video_14.csv](results/real_video_14.csv) |
| YUVA420P：YUVA119 | 119/119 | raw SHA（manifest 与 comparison 一致）119/119；候选=c99ref12 119/119；候选 SHA/bytes=记录值 119/119；三种解码方向 119/119 | 21,851,087 | [real_yuva_119.csv](results/real_yuva_119.csv) |
| **旧四布局合计** | **646/646** | 全部逐项零失败；`suites_passed: true` | — | [real_summary.json](results/real_summary.json) |

数据来源与边界（不夸大）：

- RGB59：59 个实际 `.rgb8` 文件都在 `bin/qoi-next-research/data/round8/actual_rgb8/streams`，脚本解析 QNRG 头/payload/CRC/补零并与提交的 `stream_sha256`/payload_bits 核对，再迁移为 QNC2 与实际候选编码逐字节比较。
- RGBA148：raw 由 `rgba11/results/raw_inputs.csv`（119）与 round11/round12 ignored raw（25+4）提供，raw SHA 逐项核对；候选流的 SHA/bytes 对 `copy799/actual_148.csv` 的 `copy_sha256`/`copy` 全部一致（即 copy799 黄金流 SHA）。未打开旧 saved QNC2 文件，而是由 copy799 编码器现场重建并与记录 SHA/bytes 核对。
- YUVA119：raw 路径/SHA 来自 `perf13/manifests/yuva_full119.tsv`，并与 `yuva11/results/comparison.csv` 的 raw/stream SHA、total_bytes 互核；流由 c99ref12 与候选现场重建。未打开旧 saved QNC2 文件。
- I420 306 与 video14：raw 来自 `bin/qoi-next-research/data/**/*_i420.raw`（auto_cam 回退 round6/raw/auto）；对照为 c99ref12 编码器，不依赖旧 .qnc2 文件。

## 4. 新四布局、合成与负向/策略/API 覆盖（本段重跑）

### 4.1 合成：复用并扩展 geom13

- [tests/geom13_reuse.c](tests/geom13_reuse.c) 是 geom13 `geom13_test.c` 的逐字节副本（仅 include 从 `../proto/qoi_next.h` 改为 `../qoi_next.h`）。对 8 profile × 26 个尺寸 × 零/常量/梯度/伪随机/隔行重复/稀疏图案做编码、parse_header、描述符与 raw 回环，**10,592 checks / 0 failures**（日志 [geom13_reuse_stdout.txt](results/geom13_reuse_stdout.txt)）。其中还包含 flags 256 枚举、65536×65536 raw 上限、编码 flags/format 校验、新四布局 7×5 随机流逐前缀截断/尾随/CRC/out_format 检查。
- 扩展 [tests/negative14.c](tests/negative14.c)：**4,498 checks / 0 failures**，分组如下（实际计数）：

| 分组 | checks | 内容 |
|---|---:|---|
| flags_headers | 290 | 256 个 flags 精确集合（8 accepted + 248 ERR_FLAGS）；接受值 format/flags/header_size 核对；5 个历史 flags 拒绝；7 个旧 magic→LEGACY；MAGIC/短头/NULL 参数；10 个 ULEB/上限向量；4 组 ULEB 头长；65537 宽度上限 |
| decode_flags（本段新增） | 775 | 256 个 flags 经 `qoi_next_decode`：接受 8 个走到长度检查（7 B 头→ERR_TRUNCATED）、248 个→ERR_FLAGS；每次失败 out=NULL 且描述符清零；全部断言 `r≠ERR_UNSUPPORTED`；5 个历史 flags 禁用；`ERR_UNSUPPORTED` 枚举存在且与 FLAGS/OK 不同（完整参考永不返回，仅部分实现保留） |
| encode_args | 100 | 8 format × 6 flags 矩阵；零宽高、>65536、65536² raw 上限、format 8..15、NULL 指针 |
| truncation_all_formats | 2,995 | 8 profile 各一条 9×4 代表流的**每个**截断前缀共 993 个；每个前缀 3 项检查（解码非 OK、失败时 out=NULL、失败时 d 清零）+ 全流基例 |
| trailing_crc_padding | 184 | 8 profile：尾随 00/FF；尾部 4 字节逐个翻转→ERR_CRC；每 profile 一个已知载荷位非整字节流把最后载荷字节高位 0x80 置位并重算 CRC→ERR_PADDING（外加基例编码） |
| copyup_policy | 44 | RGBA 8/16/24/32×2 全黑：1/2/3 组 COPY_UP（3/6/9 bit）与 4 组 RUN（10 bit）逐字节期望流；旧 RUN 表示仍合法；RGB 保持 RUN 且合法 COPY_UP 被解码接受；y=0 COPY_UP→PREFIX；RUN 越行→RUN；row_bytes=49152 合法与 49153（W=12289）→PREFIX；256 组 flush 后余 1/2 组 COPY_UP（W=2056/2064） |
| crafted | 95 | INDEX2 未写非零槽、RGB INDEX(EMPTY)、0xF0..0xFD RGBA 非法；REF17 零槽/INDEX2 零槽合法；I420 首行 UP→PREFIX、inner15→GRAMMAR、tag14 转义 u<4；**Rice q>255 与 u>255→ERR_BITS（本段新增 2 项）**；I422/I444 1×1 全零；三个 alpha YUV 1×1 CONST_RUN；gap8 首行 pred=1 PREFIX、合法非最短 gap8、u==0 GRAMMAR、零段越界 RUN、gamma k>16 RUN；REPEAT y0 PREFIX、CONST 越界 RUN、0x15 legacy UP 首行 PREFIX、短尾 ext0 RUN |
| api | 15 | KEEP/原生 out_format 成功、错配 ERR_ARG 且 d 清零/out NULL；NULL stream 不写 d/out；NULL d/out_pixels；失败清空；零载荷 ERR_LIMIT |
| **合计** | **4,498** | 全部 0 失败；ASan/UBSan 同计数通过 |

- 未跑项（明确）：C sanitizer 覆盖上列 C 自测（10,592 + 4,498 + 346）；未对 646 条旧实流、646 条派生流或 CLI 全量跑 ASan/UBSan。未做随机 fuzz 扩展；逐前缀截断只覆盖 8 条代表流（993 前缀），padding 仅每 profile 一条构造流；功能/字节覆盖不能读作对所有可能输入的全量证明。

### 4.2 新四布局的实际素材派生覆盖（不是原生实拍流）

因旧语料没有原生 I422/I444 采样，驱动用 [tools/derive14.c](tools/derive14.c) 对现有实际 raw 做确定性转换，再对新 profile 编码→解码→逐字节回环并核对 flags/尺寸；全部条目实际执行，结果记录于上一段，本段未重跑（候选头未变）。结果如下：

| 新 profile | 来源/派生 | 实测 | header/flags | 总 raw 字节 | 总流字节 | 明细 |
|---|---|---:|---|---:|---:|---|
| I444 `0x81` | RGB59 raw → BT.601 整数 YUV444（分离平面） | 59/59 | 59/59 | 1,161,307,146 | 272,189,731 | [derived_i444_from_rgb59.csv](results/derived_i444_from_rgb59.csv) |
| YUVA444P `0x95` | RGBA148 raw → YUV444 + 原 A 全分辨率 | 148/148 | 148/148 | 318,129,564 | 36,848,115 | [derived_yuva444p_from_rgba148.csv](results/derived_yuva444p_from_rgba148.csv) |
| I422 `0x41` | I420 306+video14 raw → 色度行垂直复制（U/V cw×H） | 320/320 | 320/320 | 2,771,541,956 | 618,987,563 | [derived_i422_from_i420_320.csv](results/derived_i422_from_i420_320.csv) |
| YUVA422P `0x55` | YUVA119 raw → U/V 行复制，Y/A 原样全分辨率 | 119/119 | 119/119 | 225,487,518 | 21,870,704 | [derived_yuva422p_from_yuva119.csv](results/derived_yuva422p_from_yuva119.csv) |
| **合计** | 均为实际素材派生，**非**新布局原生采集/实流 | **646/646** | **646/646** | 4,476,466,184 | 949,896,113 | [real_summary.json](results/real_summary.json) |

- 合成覆盖（10,592 项）用于尺寸、边界、图案与语法/错误；实际素材派生覆盖（646 项）只证明真实像素内容与几何/回环在这四个新 profile 上正确，不能替代未来用原生 4:2:2/4:4:4 采集流做的验收。全部 646 条派生流仅保存逐项匿名 CSV（id/尺寸/字节/SHA/flags/通过位），不保存 raw 位图；raw 临时文件在 ignored `build-ref14/tmp_real` 并在每项后清理。

### 4.3 flags 交叉验证与 ERR_UNSUPPORTED 边界

[flags_cross.json](results/flags_cross.json)：候选精确接受 `0x00/0x01/0x15/0x24/0x41/0x55/0x81/0x95` 8 个；c99ref12 与 copy799 的 `flags` 扫描（用同一只读 `cli.c`、各自旧头编译）分别精确接受旧 4 个；新 4 个均被两旧实现拒绝（返回码 4/ERR_FLAGS，未写输出）；`0x04/0x05/0x0D/0x1C/0x2C` 在三实现中都拒绝。C 侧 `negative14.flags_headers` 独立枚举 256 个值并核对 8 个接受项的 format/flags/header_size；`negative14.decode_flags` 再从解码入口核对 256 个值：其余 248 个非正式值全部 `ERR_FLAGS`、失败清零、永不 `ERR_UNSUPPORTED`。完整参考实现全部八个 profile，`QOI_NEXT_ERR_UNSUPPORTED` 仅为部分实现保留（规范 §1），本参考不产生该码；历史 `0x04/0x05/0x0D/0x1C/0x2C` 仍拒绝。

### 4.4 ASan/UBSan

- `gcc -std=c99 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Wall -Wextra -Wpedantic -Wshadow -Werror` 编译零警告（日志 [compile_geom13_reuse_san.txt](results/compile_geom13_reuse_san.txt)、[compile_negative14_san.txt](results/compile_negative14_san.txt)、[compile_failalloc_san.txt](results/compile_failalloc_san.txt)）。
- `ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1`：geom13 复用 10,592/0、negative14 4,498/0、failalloc 346/0，均 exit=0；日志无 ASan/UBSan/泄漏报告（[geom13_reuse_sanitizer.txt](results/geom13_reuse_sanitizer.txt)、[negative14_sanitizer.txt](results/negative14_sanitizer.txt)、[failalloc_sanitizer.txt](results/failalloc_sanitizer.txt)）。覆盖边界如上，不是全量语料 sanitizer。
- **失败与修复记录（ref15 勘误）**：首次提交的 [results/negative14_sanitizer.txt](results/negative14_sanitizer.txt) 实际只有一行 UBSan 报告加 `exit=1`：`research/qoi-next/c99ref14/tests/negative14.c:63:47: runtime error: shift exponent 32 is too large for 32-bit type 'unsigned int'`；原因是测试辅助 `bp()` 在 `n>32` 时（`copyup_policy` 等组构造位流时逐位推进）对 32 位 `v` 右移 `i>=32`，默认 `UBSAN_OPTIONS=halt_on_error=1` 中止。该日志已原样保留为 [results/negative14_sanitizer_initial_exit1.txt](results/negative14_sanitizer_initial_exit1.txt)（SHA `aa107c94…`）。修复仅在测试 `bp()` 的条件前加 `i < 32 &&`（超出 32 位的零位仍逐位推进并写入零初始化缓冲区），`qoi_next.h` 未改。随后用相同 SAN 编译参数与运行环境变量 fresh 重跑 `QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh`（rc=0；全套 stdout 存 ignored `bin/qoi-next-research/build-ref15/ref14_run_all_skipreal.log`），三份日志均为最终 `exit=0` 版本（negative14 日志 SHA `26cb0b7a…25cd`）。

### 4.5 分配失败注入（本段新增）

- [tests/failalloc.c](tests/failalloc.c)：包含候选头前仅重映射 header 内 `malloc/realloc` 到计数器包装（库头先包含，避免宏影响标准库声明）；对 8 format × 3 尺寸（17×5、64×64、257×3）= 24 例依次把编码器每个分配点注入失败：`qoi_next_encode` 全部返回 `ERR_CAPACITY`、`out_stream` 不产出（保持 NULL）、无泄漏（ASan 泄漏检测通过）；在基准分配次数处恰好恢复成功且流逐字节一致；`qoi_next_parse_header` 调用计数 0（不分配）；`qoi_next_decode` 仅一次输出 `malloc`：注入失败返回 `ERR_CAPACITY`、`out_pixels=NULL` 且描述符清零，恢复后逐字节回环；`out_format` 错配在分配前以 `ERR_ARG` 拒绝（0 次分配）；非法 format 编码 0 次分配即 `ERR_FLAGS`。**346 checks / 0 failures**，O2 与 ASan/UBSan 均通过（[failalloc_stdout.txt](results/failalloc_stdout.txt)、[failalloc_sanitizer.txt](results/failalloc_sanitizer.txt)）。

## 5. 规范复核摘要（详见 qnc2-spec14/REPORT.md）

- [QNC2-spec.md](../qnc2-spec14/QNC2-spec.md) 29,398 B；PDF 873,194 B；PDF **2 页 A4**，SHA-256 `ce2e0cd9ab247dbeb8a6bcbe98b55da91fe961e8e5c09306d0cd65c80adae650`；MD SHA `13bb1a9b…8e41`；HTML SHA `8894b3d7…a0df`。较 spec12：MD `fc2eb268…`→`13bb1a9b…`、PDF `5833859e…`→`ce2e0cd9…`（标题改“八个正式 profile（第十四轮合入候选）”并新增八布局/§3.4/示例/800 口径；本段再修正 §6 示例缺字节并补 Alpha 未冻结状态）。
- 规范正式写入：八布局 flags/采样/几何/全分辨率 alpha；§3.4 RGBA 1–3 完整组 all_up→L 个 COPY_UP（3/6/9 bit）、L≥4/不匹配/y=0/row>49152/RGB→RUN、256 组先 flush；D 同时接受 RUN 与 COPY_UP，旧流兼容；操作码/句法/最小流/示例/错误条件/800 行口径；状态段明示 `c99ref14` 八布局正式参考候选、`c99ref12` 历史四布局基线、**最终 Alpha 载荷尚未作产品冻结**。
- 独立验证（[../qnc2-spec14/validation.json](../qnc2-spec14/validation.json)）：pypdf/PyMuPDF/原始 Count 均 2 页；13 条关键公式三抽取器均存在；460/460 行内 code span 在 PDF 文本中；15/15 `examples.json` 独立解码；**11/11 §6 Markdown 表 hex 独立解码并与 `examples.json` 对账**（新增检查，拦截本次缺 `00` 类错误）；逐页 150 dpi 渲染（1240×1754）哈希记录在 validation.json；参考交叉 896/896 + 12/12 + 15/15（[crosscheck_results.json](../qnc2-spec14/crosscheck_results.json)，errors=[]）。
- 为压回 2 页，打印 CSS 仍为正文 6.35pt、表格 5.72pt、页边距 4/5mm，未删解码必需规则；实际迭代曾 3 页（页 3 最后 135 字符），初版精排 2 页 869,307 B，本段修正后仍 2 页 873,194 B。印刷字号偏小是残余取舍，由 lead 决定是否接受或另放宽页数；PDF SHA 随 Chrome 时间戳变化，重建会变。

## 6. 实际与估算分离 / 未做与剩余缺口

- **实际**：§1 表中全部候选/来源 SHA、计行、C 与真实套件通过数（真实大流为上一段全量记录，本段复核摘要/CSV）、字节合计、sanitizer 退出码、failalloc 注入结果、规范页数/公式/code span/示例/交叉计数、渲染哈希。
- **未测/未给结论**：未做任何性能、吞吐、指令数、内存访问或 SIMD/CUDA 工作；未对本文候选与旧 798 跑速度对比（性能归 perf14/lead）。没有原生新布局实拍海量验收；新布局只有合成 + 实际素材派生两类实际执行覆盖。未跑 ASan/UBSan 全量 1,292 条流；未跑独立 C++14 工程层/流式接口；未改正式目录或顶层文档；未 `git add`/`commit`/`stage`。
- **未同步（下一轮）**：`research/qoi-next/stream13` 仍是上一轮四布局/flags 集合与旧 RUN-only 编码（正式平面入口仅 0x01/0x15，0x00/0x24 走独立 RGB 流式入口；新四 flags 不在其入口表），未实现 copy799 短段 COPY_UP 编码选择、八布局 4:2:2/4:4:4 平面流式及黄金 SHA 更新；本轮只完成 C99 参考候选与规范。
- **正式采用**：按用户 review-rate13，copy799 E 已正式采纳；本目录提供 **八布局正式参考候选**（799 计行，800 预算，含两页规范与全量回归证据）；`c99ref12` 保留为历史四布局基线；**Alpha 载荷未冻结**；顶层 PLAN/README/docs 与工程层同步由 lead/下一轮完成。
- **遗留细节**：上一段 `tests/run_real_tests.py` 首次清理合并时，YUVA 清单误用逗号分隔导致两个 YUVA 套件未产出；已修正为 TSV 制表符并重跑 `yuva`、`dyuva422p` 及 `--merge`，最终 [real_summary.json](results/real_summary.json) 为全 9 套件通过（旧 646 / 新 646），[real_summary_stdout.txt](results/real_summary_stdout.txt) 已刷新为最终值。此前缺套件的中间 stdout 不再作为结论。

## 7. 复跑

在 worktree 根目录的 WSL 环境运行（只写 ignored build/ref14 区域）：

```sh
# 全量：构建、计行、provenance、10,592 + 4,498 + failalloc 346、ASan/UBSan、旧实流646、派生新流646、flags交叉
QN_REAL_JOBS=4 bash research/qoi-next/c99ref14/run_all.sh
# 仅 C/计行/构建（快速；本段验证使用）：
QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh
# 单独重跑某个真实套件（可选值见脚本 SUITES）
python3 -B research/qoi-next/c99ref14/tests/run_real_tests.py --suite yuva
python3 -B research/qoi-next/c99ref14/tests/run_real_tests.py --merge
```

规范构建/校验复跑命令见 [../qnc2-spec14/REPORT.md](../qnc2-spec14/REPORT.md) §3（需 Windows 临时 venv 的 markdown-it-py/pypdf/pymupdf 与 Chrome）。需先由 `run_all.sh` 生成 ignored `build-ref14/qnref`，再跑 `qnc2-spec14/crosscheck_ref.py`。

## 8. 关键交付文件 SHA-256

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| [qoi_next.h](qoi_next.h) | 35,892 | `fb08f73331a53f7501de76fbb7b6da90c7cc20dab1a40450253e7e896ba7917f` |
| [qnref.c](qnref.c) | 6,267 | `a58a88290d76ec9f2ef533fb6d69c0e6710a1e7b8bb6ca5f859ae8c217aac8a3` |
| [count_lines.py](count_lines.py) | 4,435 | `3b566213ca847c7103fe2836590c809a2f611bcee22dcde0954f29dcf39732bd` |
| [run_all.sh](run_all.sh) | 4,912 | `df0bbe70944cab16fca37d24814b86c9d20d9ebc759aaa8948c0a201e7950f6a` |
| [tests/geom13_reuse.c](tests/geom13_reuse.c) | 11,647 | `0e671a48992338ea5d0742a6073b0fb491584589698922d4c557d0378b009fe2` |
| [tests/negative14.c](tests/negative14.c) | 33,078 | `62de4b98d5403eafb72a7c2e65ee1c5dd50c302a6f0544deb732c9ee7905705c`（ref15 勘误后；原 33,068 B SHA `f1c9b1b2…b94c` 仅差 `i < 32 &&` 一行） |
| [tests/failalloc.c](tests/failalloc.c) | 7,041 | `f4a7304ed570170d1a8e04890b99a88dcd7faca5cb23d20b3f99ccad1af5bdfe` |
| [tests/run_real_tests.py](tests/run_real_tests.py) | 28,776 | `4d2f53e6f74fd5b7ed1cad7ab99978d4aecb9d0123afaec63317081450dd0a24` |
| [tools/derive14.c](tools/derive14.c) | 3,373 | `fb69f64de0a60106fc501f8201d41a5e700f3cf7af43e4fee32a72eb739607dd` |
| [tools/provenance.py](tools/provenance.py) | 4,318 | `674e391c2914ace3bdbdb28c150a4d2d5037b5472af4c27202f83227bd7e2ce4` |
| [PROVENANCE.json](PROVENANCE.json) | 2,248 | `17eecfd17b3d410f40d88c6efc4bf5e10ef3f3c72ac78647b3e19f854040143f` |
| [results/candidate_from_review13_proto.patch](results/candidate_from_review13_proto.patch) | 970 | `3446b48af298881dd4272c5644df4d7e7ab9ca20e1c0c9cd9db01fbcbecbe8c0` |
| [results/real_summary.json](results/real_summary.json) | 5,689 | `6e8e4aadf521175d04b401994ea1042069017472cd00134d2df85e197cf22ee9` |
| [results/negative14_stdout.txt](results/negative14_stdout.txt) | 481 | `26cb0b7a8cb8ef3574174e40ec030c50be406cb7c054392c38da5d159acd25cd` |
| [results/negative14_sanitizer.txt](results/negative14_sanitizer.txt) | 481 | `26cb0b7a8cb8ef3574174e40ec030c50be406cb7c054392c38da5d159acd25cd`（fresh 复跑后；旧 exit=1 证据见下行） |
| [results/negative14_sanitizer_initial_exit1.txt](results/negative14_sanitizer_initial_exit1.txt) | 137 | `aa107c94bd9b983ecd08934ae7a5c93b02b064fb4954c1f7adeea483a175a4cc`（原始失败日志，保留） |
| [results/failalloc_stdout.txt](results/failalloc_stdout.txt) | 37 | `7be7e9c82eb73339634a7b93b9b56379bf8f1afc3894b67750dc841ea5d18db6` |
| [results/compile_failalloc.txt](results/compile_failalloc.txt) | 158 | `7da82cd769e4f4218b0ff0866c5e663811af92388b67c89c0322149c141971a0` |
| [results/geom13_reuse_stdout.txt](results/geom13_reuse_stdout.txt) | 39 | `30333f55560898e93f593e8d141d61cb91402fcc426045123b9208623906334f` |

注：本报告自身不列哈希；表中为定稿时实际文件值。候选、真实结果与规范哈希均以本报告所述最终运行文件为准。
