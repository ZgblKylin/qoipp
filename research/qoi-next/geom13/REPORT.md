# GEOM13 REPORT：YUV 4:2:2 / 4:4:4 与 alpha 几何扩展的规范/实现成本（P1）

- 任务：共享 `task-75`；tree `tree-0d5c83f0c4888f01`；起始提交 `20f0cec`（工作树当时干净）。
- 写入范围：仅 `research/qoi-next/geom13/` 与 ignored `bin/qoi-next-research/build-geom13/`；未改 `research/qoi-next/c99ref12/`、旧目录或其它 agent 目录；未 `git add`/`commit`/`stage`。
- 状态：**P1 评估结论，不是正式格式变更**。没有新增正式操作码/压缩机制，没有新增正式 profile；alpha 载荷仍未冻结。本轮不做性能结论或计时。
- 只读依据：[qoi-next-plan.md](../../../qoi-next-plan.md)（范围/预算）、[c99ref12/qoi_next.h](../c99ref12/qoi_next.h)（798 四布局基线）、[c99ref12/FORMAT.md](../c99ref12/FORMAT.md)、[c99ref12/REPORT.md](../c99ref12/REPORT.md)、[yuva11/FORMAT.md](../yuva11/FORMAT.md)、ignored `review-rate11/REVIEW.md` 与 `review-rate12/{REVIEW.md,QNC2-spec.md,FORMAT.md}`。

## 1. 结论

**在 800 计行预算内可以接入全部 4 个新平面 profile（I422/YUVA422P/I444/YUVA444P），但余量只有 1 行；自然写法为 803 行，超 3 行。** 本结论来自可编译原型与 10,592 项自动检查，不是估算。

| 项目 | 实测结果 | 证据 |
|---|---:|---|
| c99ref12 基线 | **798** counted / 852 physical；模块 29/66/270/303/130 | [results/line_census.json](results/line_census.json) |
| 自然四 profile 原型 | **803** counted（+5）/ 850 physical；模块 35/66/270/305/127 | [proto/qoi_next_natural803.h](proto/qoi_next_natural803.h)、[results/natural803_count.txt](results/natural803_count.txt) |
| 内联单用途反向查表后的最终原型 | **799** counted（+1）/ 846 physical；模块 35/66/270/305/123 | [proto/qoi_next.h](proto/qoi_next.h)、[results/summary.json](results/summary.json) |
| C 自测 | **10,592 checks，0 failures** | [results/geom13_test_stdout.txt](results/geom13_test_stdout.txt) |
| ASan+UBSan | 10,592 checks，exit 0，无 sanitizer 报告 | [results/sanitizer_stdout.txt](results/sanitizer_stdout.txt) |
| 旧 4 布局跨版本 | 编码流逐字节相同 64/64；基线解新流 64/64；新解基线流 64/64 | [results/summary.json](results/summary.json) |
| 新 4 布局 | 往返 64/64；旧 798 解码器对全部 64 条新流返回 `ERR_FLAGS` | 同上 |
| flags 256 枚举 | 新解码器精确接受 8 个值；旧解码器精确接受原 4 个；新 4 值均被旧解码器拒绝 | 同上 |

**建议（需 lead/user 决定，本轮未改预算）**：若坚持原 800 行上限，接受 799 计行的表驱动版本并明确不再给 C99 加功能（余 1 行）；若希望保留自然写法/后续修正余量，建议将 8-profile C99 参考预算小幅调到 810 或 820 计行（RGB/RGBA ≤600 不变）。不建议为凑 800 删除校验或改正式四布局语义。规范页数需 spec 负责人单独实测；本提案未写入当前四 profile 两页规范。

## 2. 范围、基线与当时环境

- 原计划范围：每分量 8 bit 的 RGB、YUV 4:4:4、4:2:2、4:2:0，均可带全分辨率 alpha；纯 C99 参考实现 RGB/RGBA ≤600 行、含 YUV ≤800 行；规范 ≤2 页 PDF。计划表建议共享核心约 450、RGB/RGBA 约 150、YUV 增量约 200 行。
- 当前正式 C99 参考只实现 RGB24 `0x00`、RGBA32 `0x24`、I420 `0x01`（flags7）、YUVA420P `0x15`（ROW RUN+gap8），共 798 计行；其中 YUV/planar 模块已 303 行，**原建议的 YUV 增量约 200 行已被超过**，800 总预算本来就接近上限。
- 原计划中的“扫描组 32×1/16×1 分量块”表不是当前 QNC2 的语法：当前码流是**按平面顺序**的 flags7/GH 或 ROW RUN+gap8 语法，不存在组内 Y/U/V 分量块交错。因此扩展采样几何只需改变各平面尺寸，不需要新增组标签、字典或调度状态。
- 只读发现（未修改）：`c99ref12/FORMAT.md` 首页仍称“c99ref11”，§7 仍写 873 行；而 c99ref12 的报告/实际头文件与本轮实测为 798 计行。本轮以 798 文件与复核报告为准；该文档是否需同步由 lead/owner 决定。

## 3. 最小设计摘要（详见 [DESIGN.md](DESIGN.md)）

**flags**：使用原有 bits6..7（原保留=0）作为采样代码：`0=4:2:0`、`1=4:2:2`、`2=4:4:4`、`3=保留`；低 6 位原义不变。旧 `0x00/0x24/0x01/0x15` 不变，历史 `0x04/0x05/0x0D/0x1C/0x2C` 仍拒绝。新精确 flags：

| 新 profile | flags | sampling | sx×sy | alpha | 行包络/块语法 |
|---|---:|---:|---|---:|---|
| I422 | `0x41` | 1 | 2×1 | 0 | flags7（复用 I420 语义） |
| YUVA422P | `0x55` | 1 | 2×1 | 1 | ROW RUN + gap8（复用 `0x15` 语义） |
| I444 | `0x81` | 2 | 1×1 | 0 | flags7 |
| YUVA444P | `0x95` | 2 | 1×1 | 1 | ROW RUN + gap8 |

兼容性：解码器仍只按完整 flags 查表；旧解码器对含高两位的新 flags 自然返回 `ERR_FLAGS`，不会误解；新解码器接受恰好 8 个 flags，其余 248 个全部拒绝。容器 magic/头/ULEB/CRC/补零/尾随规则不变。

**几何与 alpha**：`cw=ceil(W/sx)`、`ch=ceil(H/sy)`，无边缘填充样本；平面顺序 Y,U,V[,A]，各平面独立、无跨平面预测。**所有 YUV alpha 均为全分辨率 `W×H` 的最后平面（straight alpha）**，与现有 `0x15` 一致，不采用色度尺寸的 alpha。I422 raw=`WH+2·cw·H`，YUVA422P=`2WH+2·cw·H`，I444=3WH，YUVA444P=4WH。奇数宽高：4:2:2 仅宽度上取整，高度保持 H；4:4:4 三/四个平面均 W×H。65536×65536 对全部 profile 因 raw>0xFFFFFFFF 返回 `ERR_LIMIT`。

**操作码/状态**：没有新增。I422/I444 用 flags7（首行无行位、y>0 COPY_ROW 1 bit、16 样本 GH/Rice/截断 Rice/zero-RUN/UP、短尾 GH、无 gap8/ROW RUN）；YUVA422P/YUVA444P 用 ROW RUN+gap8（每平面 0/10/11 行包络，CODED_ROW 内 GH 与 gap8）。块头、gamma、gap8 体、错误判定逐字复用现有函数，只改变喂给它们的 `pw,ph`。

**需参数化的共享点**：格式枚举与 `QnFmt {flags,sx,sy,alpha,rowrun}[8]` 表；`qn_raw_size`（sx/sy/alpha）；`qn_yuv_put/get`（参数改 `const QnFmt *`，`cw=(W+sx-1)/sx`、`chh=(H+sy-1)/sy`，`np=f->alpha?4:3`、`rowrun=f->rowrun`）；`qoi_next_parse_header`/`qoi_next_encode`/`qoi_next_decode` 的 flags/format/alpha 选路；API enum 追加 4..7。**未改动**：`qn_row_put/get`、`qn_block`、`qn_plan`、`qn_gh_put/get`、`qn_gamma_*`、`qn_gap/qn_gap_get`、`qn_zero_run`、`qn_rowrun_flush`、RGB/RGBA 全部、CRC/容器/ULEB。逐函数行数见 [results/line_census.csv](results/line_census.csv)。

## 4. 行数实测与 800 行判定

计行脚本与 c99ref12 相同规则（去注释后非空非纯注释物理行；预处理/宏/表/校验均计入）；见 [count_lines.py](count_lines.py) 与 [analyze_lines.py](analyze_lines.py)。

| 版本 | counted | physical | 模块 api / bit-crc / RGB | planar / container | 相对 798 |
|---|---:|---:|---|---|---:|
| c99ref12 基线 | 798 | 852 | 29 / 66 / 270 | 303 / 130 | 0 |
| 自然四 profile 原型 | 803 | 850 | 35 / 66 / 270 | 305 / 127 | **+5** |
| 最终原型（内联反向查表） | 799 | 846 | 35 / 66 / 270 | 305 / 123 | **+1** |

差异来源（最终 799）：
- 新增格式元数据表（`QnFmt[8]`，5 行）+ enum 多 1 行 → api 模块 +6；
- `qn_yuv_put/get` 各多 1 行（从 descriptor 取 np/rowrun）→ planar 模块 +2；
- 删除原 `qn_fmt_flags`（4 行）并把仅一处使用的 `qn_flags_fmt`（4 行）内联到 `parse_header`（原调用 2 行替换为 2 行）→ container 模块 −8，`qn_raw_size` +1 → 净 −7；
- 合计 +6+2−7 = **+1**。自然版本多保留 4 行的 `qn_flags_fmt` 反向查表函数，故为 803（+5，超 3 行）。

**800 是否可能/需删减或另立预算**：
- **可能，但只到 799（余 1 行）**，且前提是保留表驱动格式元数据并内联单用途反查；不删除任何校验、不改变既有四布局语义。不采用“压行/把多语句挤成一行”来凑数。
- 本次实测净增区间为 **+1～+5 计行**（最终 799～自然 803）；只有 +1 端点落在 800 内。若不用表驱动而按 profile 复制几何/分支，属于未实现写法，粗略**估算**约 +10～+20 行（仅估算，未验证，不作为结论）。
- 自然写法 803 已超出原预算 3 行；要保留自然写法/给后续修正留余量，应另立小预算（建议 810–820）或明确接受 799/800 的无余量冻结。本轮未改预算，等待 lead/user 决定。
- 规范页数是单独风险：四 profile 已是两页 A4；新增四行 profile 表、采样位定义、几何公式与复用说明，**估算**约 +0.1–0.25 页（未排版实测）。若采纳需 spec 负责人重排、PDF 抽取验证是否仍两页；本轮 spec13 不加入未实现布局。

## 5. 验证结果（全部实际执行）

### 5.1 C 自测（最终 799 原型）

[tests/geom13_test.c](tests/geom13_test.c) 使用独立于实现的几何公式，对 8 个 profile（0..7）在 26 组尺寸上覆盖：1×1、1×2、2×1、2×2、1×7、7×1、2×7、7×2、3×3、4×1、5×7、7×5、8×8、15×17、16×16、16×1、17×5、31×3、32×2、33×3、65×2、127×3、129×1、257×1、1024×1、65536×1；图案为零、常量、梯度、伪随机、隔行重复行、稀疏；小尺寸 6 种图案全测，大尺寸受限。每例检查编码 flags 字节、parse_header 字段、h->flags、往返 raw 逐字节与描述符字段；结果 **10,592 checks / 0 failures**。

其他检查：
- 256 个 flags 枚举：新解码器精确接受 `{0x00,0x24,0x01,0x15,0x41,0x55,0x81,0x95}`，其他全 `ERR_FLAGS`；每个接受值的 `fmt`/`flags` 对应正确。旧 798 解码器用同一枚举只接受原 4 个值，且拒绝全部新 4 值。
- 编码参数：8 个 format × flags∈{0,1,2,3,0xFF,0xFFFFFFFF}；只有 profile 期望值（alpha YUV=1，其余=0）成功，其余 `ERR_FLAGS`；format 8..15 `ERR_FLAGS`。
- 上限：每个 format 的 65536×65536 encode/parse_header 均 `ERR_LIMIT`；65537 宽的 ULEB 头 `ERR_LIMIT`。
- 新 profile（4..7）7×5 随机流的每一个真截断前缀（长度 0..size-2）均拒绝且 `*out_pixels=NULL`；追加尾随字节→`ERR_TRAILING`；CRC 末字节翻转→`ERR_CRC`；`out_format` 不匹配→`ERR_ARG`；指定原生 format→成功且逐字节相等。
- 负向/上限之外，新 profile 的逐前缀测试与 65536×1 大宽端测试共同覆盖了短尾、满 16 块、奇数宽、行重复/常量行包络。

### 5.2 与旧 798 基线的独立可执行文件对拍

[tests/cli.c](tests/cli.c) 分别以 `-I c99ref12` 和 `-I geom13/proto` 编译为 `cli_base`/`cli_geom`（同一源码、不同头文件），由 [tests/run_tests.py](tests/run_tests.py) 驱动：

- **旧 4 布局**（格式 0..3 × 尺寸 1×1、7×5、17×5、33×3 × 图案 zero/const/random/rowrep，共 64 例）：基线与新原型编码流逐字节相同 **64/64**；基线解码新流回 raw **64/64**；新原型解码基线流回 raw **64/64**。无错误。
- **新 4 布局**（格式 4..7 × 同上 4 尺寸 × 4 图案，共 64 例）：新原型往返 **64/64**；旧 798 解码器对 64 条新流全部以返回码 4（`ERR_FLAGS`）拒绝且不写输出 **64/64**。
- flags 独立可执行文件扫描：见 [results/summary.json](results/summary.json) 的 `flags` 字段（`geom_exact=true`、`baseline_exact=true`、`new_flags_rejected_by_baseline=true`）。
- 以上 64+64 例的流/raw 只放在 ignored `build-geom13/tmp/`；未写入 tracker。新格式在 64 例中总流字节 I422=1200、YUVA422P=1676、I444=1633、YUVA444P=2104（仅作运行证据/健全性，不作压缩率结论；样本量小且混合尺寸）。

### 5.3 sanitizer 与编译

- GCC 16.2.1 `-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` 零警告（三次编译：C 测试、cli_geom、cli_base；见 [results/compile.log](results/compile.log)）。
- `-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer` 全 C 自测：exit 0，SUMMARY 10,592/0，无 ASan/UBSan/泄漏报告；见 [results/sanitizer_stdout.txt](results/sanitizer_stdout.txt)。
- 自然 803 版本单独编译/运行同一 C 自测也曾通过（10,592/0）；见 [results/natural803_test_stdout.txt](results/natural803_test_stdout.txt)。CLI 跨版本全量结果以最终 799 版本为准。

## 6. 未做/限制

- **没有用真实素材运行新 profile 或重跑正式四布局的全部留出集/真实语料**（没有重跑 I420 306、RGB 59、RGBA/YUVA 119+ 等）；本轮验证全部为确定性合成输入与 64+64 跨版本对拍。这不是正式格式采纳/全码流交付，不能把 P1 结果说成已通过真实图像验收。
- 没有做任何性能/吞吐/内存工作集/计时测量；也没有做 SIMD、CUDA、流式 C++14 接口、packed/NV12/YUYV 适配或调用方 stride/输出布局转换。
- 原型只支持 contiguous planar raw 的 8 个 profile；4:4:4/4:2:2 的包装/布局适配层未实现；无新操作码/预测器/字典。
- **未修改正式 798 基线、规范、PDF 或任何正式 flags 表**；spec13 已确认本轮 PDF 仍为四 profile 两页。新 flags 仅是本报告的设计提案；如果未来采纳，仍需 spec 改动/PDF 重排（页数未实测）、真实素材验证与 lead/user 决策。
- 小限制：c99ref12 的 CLI `qnref.c` 未用于本次原型（仅作为只读参考）；原型是整图 API，不涉及计划中的固定历史/workspace 等工程层约束。

## 7. 复跑与交付物

在工作树根（WSL）运行：

```sh
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/geom13/run_all.sh          # 编译 + C 自测 + flags/跨版本对拍，写 results/summary.json
python3 research/qoi-next/geom13/count_lines.py   # 最终 799 原型计行
python3 research/qoi-next/geom13/analyze_lines.py # 基线/自然803/最终799 census + patch
# 可选 ASan/UBSan（见 §5.3）
```

所有编译物、临时 raw/流、sanitizer 二进制在 ignored `bin/qoi-next-research/build-geom13/`。交付物：

- [DESIGN.md](DESIGN.md)：最小 flags/几何/alpha 设计、备选方案、需参数化共享函数、规范改动提案、边界向量、预算/规范风险。
- [REPORT.md](REPORT.md)：本报告（含步骤与决策记录）。
- 原型：[proto/qoi_next.h](proto/qoi_next.h)（799 计行，主原型）、[proto/qoi_next_natural803.h](proto/qoi_next_natural803.h)（自然 803 计行对照）、[proto/geom13.patch](proto/geom13.patch) 与 [proto/geom13_natural803.patch](proto/geom13_natural803.patch)（对 c99ref12 的只读差分）。
- 脚本：[count_lines.py](count_lines.py)、[analyze_lines.py](analyze_lines.py)、[tests/geom13_test.c](tests/geom13_test.c)、[tests/cli.c](tests/cli.c)、[tests/run_tests.py](tests/run_tests.py)、[run_all.sh](run_all.sh)。
- 结果：[results/summary.json](results/summary.json)、[results/line_census.csv](results/line_census.csv)、[results/line_census.json](results/line_census.json)、[results/boundary_vectors.csv](results/boundary_vectors.csv)、[results/flags_map.csv](results/flags_map.csv)、[results/geom13_test_stdout.txt](results/geom13_test_stdout.txt)、[results/sanitizer_stdout.txt](results/sanitizer_stdout.txt)、[results/natural803_count.txt](results/natural803_count.txt)、[results/natural803_test_stdout.txt](results/natural803_test_stdout.txt)、[results/compile.log](results/compile.log)。

**最终判断**：最小几何扩展设计可行且不改任何解码操作码；实测 798→799（+1 计行）在 800 内，但自然写法 803 超 3 行，余量仅 1 行。请 lead/user 决定按 800 冻结还是给 8-profile 参考小幅预算余量（建议 810/820）；本轮不冻结新布局/alpha，不改正式四布局基线。
