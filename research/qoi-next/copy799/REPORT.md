# QOI Next 第十三轮 copy799：短 RUN→COPY_UP 策略验证报告

- 任务：共享 task-72；Timeline tree=tree-0d5c83f0c4888f01；owner copy799；分支 feat-qoi-next，用户提交 20f0cec。
- 写入范围：仅 `research/qoi-next/copy799/` 与 ignored `bin/qoi-next-research/build-copy799/`；未修改其他 agent/旧目录；未 git add/commit/stage。原始 raw、实际流、编译物只在 ignored build；tracked 只源码/规范草案/报告/匿名小 CSV/小日志。
- 口径：本报告字节/节省全部来自实际完整 QNC2 流与实际回环；144 项设计集与第十二轮 4 项分开；无速度结论（性能归 perf13）。

## 1. 结论摘要

**通过（编码策略正确性/兼容/预算）。** copy799 候选（review-rate12/copy799 源 SHA 5dbf37e7…）相对 798 基线只改编码策略与等价的 flags 查表实现，未新增解码操作码；在 148 项实际完整 QNC2 上原 798 解码器全部逐字节回 raw，候选自身解码全部回 raw；144 项基线与候选合计、分组、逐项 SHA/字节与审阅 actual.csv 完全一致；合成边界、负向、分配失败、ASan/UBSan 均零失败。

- 144 项：基线 38,929,148 B → 候选 38,796,880 B，实际省 **132,268 B**；137 小 / 7 平 / 0 大；QOI 合计 52,225,429 B，候选相对 QOI strict 胜 **143/144**（基线 142）；r11a10 1672→1625（对 QOI 1588，+37），r11a23 798→690（对 QOI 701，−11）。
- 新 4 项（单列，不混 144）：基线 1,456,066 → 候选 1,455,071，省 995 B，4 小 0 平 0 大；QOI 2,343,840 B，候选 4/4 严格胜。
- 候选源码预算：原 count_lines 脚本 **799 counted / 854 physical**；模块 29/66/274/303/127；qnref.c 117/120 不计核心。
- 严格 C99 编译（-O2 -Wall -Wextra -Wpedantic -Wshadow -Werror）：基线/候选/独立变体均 rc=0、日志 0 字节零告警。
- 独立验证变体 indep/（只改策略、保留 798 容器与 flags 实现）在 148/148 项与候选流 SHA 逐字节一致。
- 工作树补丁规范化：tracked 的 `copy.patch`、`indep/indep.patch`、`spec_3_4_copy799.patch` 是由相同源/目标重新生成的 **-U0 零上下文统一补丁**（去掉空行上下文与尾随空白，便于通过暂存空白检查；修改内容、插入位置与结果不变），§3.4 补丁同时修正为可实际应用的单 hunk。已用 WSL GNU patch 实测 `copy.patch` 复现候选 SHA `5dbf37e7…`、`indep.patch` 复现 indep 文件逐字节、`spec_3_4_copy799.patch` 成功插入段落；WSL `git apply --check` 对 `copy.patch`/`spec_3_4_copy799.patch`（相对当前基线）返回 0。下表 review copy.patch SHA `56302de0…` 指 ignored 中审阅原文件；tracked 副本及其余文件 SHA 见 [artifacts_sha256.txt](artifacts_sha256.txt)。
- verify13 已独立复核并回报：自编原版 798 重编 148 条基线 SHA 全等；我的候选流 148/148 由其原版 798 解码回 raw；核心字段与其 actual 一致；694 合成/差分与 457 负向独立通过。该结果为其独立证据，不是引用我的测试。

## 2. 候选来源与修改审计

| 对象 | SHA-256 |
|---|---|
| 798 基线 research/qoi-next/c99ref12/qoi_next.h | d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0 |
| 审阅 copy799/qoi_next.h = 本轮 research/qoi-next/copy799/qoi_next.h | 5dbf37e764cabbc61ae3daf6fbc4b8bef6e7a7feec2b59ed6e230be3fe61eb94 |
| review copy.patch | 56302de03dc28715a4c1b7bb484157961c749f23b7b76fd1b2e4ac28b18cbe21 |
| review count.txt | 6dab5ad449f8f9a9bf413b61f789d8163e87f942eb45fa2a8f459412a8ee833f |
| review actual.csv | b22bd2dcc705bb10ebb6a8078189f9e6f32b7207414c4a4ba47e55c975ae429a |
| 本轮 qnref.c | ab639c4770c3eb0496421e9b60de687a11174836d405ff3da62814a1fc69b044 |
| 本轮 count_lines.py | 2950df5122795cef0f75c009569af11b2cb36b168ab97b46ac2cca9084203c64 |

- [x] 独立重放：在 WSL /tmp 对 c99ref12 副本执行审阅 copy.patch，结果 SHA=5dbf37e7…，与 review candidate 逐字节一致（CANDIDATE_REPRODUCED_EXACT；日志 build-copy799/audit/）。
- [x] 逐 hunk 审计 base_vs_candidate.diff（5 处）：
  1. `qn_run_put` 增加 `copy` 参数：`copy && run<=3` 时写 3×run bit 全 1（即 run 个 COPY_UP 前缀 111），否则原 RUN（2-bit 前缀 10 + 8-bit run−1），共 10 bit；RUN/COPY 代价与旧位序完全一致。
  2. `qn_rgb_put` 增加 `copy` 状态；移除 `changes` 计数，改 `mask` 是否为 0 判断同零；`pxbits` 与 `11+pxbits` 合并为 `maskCost=11+Σqb`，比较 `cg<=maskCost` 与原 `cg<=11u+pxbits` 等值。
  3. 每个完整组先算 `up = y && hist && memcmp(group, group-row, 8*ch)==0`；`!mask` 时先按 256 组 flush，再 `copy = ch==4 && up && (!run || copy)`，随后 run++；有 mask 时先清理挂起 RUN；行末/尾前同样带 copy flush。
  4. 仅 RGBA（ch==4）、y>0、hist（row<=49152）、8 像素与上一行同 x 逐字节相等，且当前 pending 段 1–3 组时才 COPY_UP；其余保持 RUN。
  5. `qn_fmt_flags` 改为共享 `qn_layout_flags[4]`；`qn_flags_fmt` 与 encode 使用同一表；encode 入口改为 `d->format>=4u` 返回 ERR_FLAGS，再做表索引。该重构输出等价：头部 flags 0..255 全枚举、encode format/flags 组合四处状态全等（含 fmt>3、0xFFFFFFFF、flags>1）。
- [x] 解码侧：`qn_rgb_get`、`qn_gpix`、`qn_yuv_get`、容器解析/CRC/填充检查均不在 diff 内，无新操作码。策略替换段内每像素 v==prev：解码 COPY_UP 逐像素 qn_note 因 v==prev 直接返回，RUN 完全不写 state；两者 color/prev/hint/tab2 与 left 段末一致。独立 bit 级 oracle 审计 148 流 0 违规。
- [x] 独立实现变体：`research/qoi-next/copy799/indep/qoi_next.h`（由 c99ref12 单独构造，只改策略、保留原 flags helper；809 counted / 865 physical，非预算候选）与 make_indep.py/indep.patch 留存。其流与候选 148/148 SHA 相同，并由原 798 解码器与自身解码回 raw。
- 过程记录：独立变体初版把 `memcmp(...)==0` 误写为 `!memcmp(...)==0`，首轮 all-item 对比发现 144 项流不同；修复该验证变体 bug 后重生成/重编译/重跑，最终 issues=[]、indep_match 148/148。该缺陷只在验证变体，从未进入候选或审阅流。

## 3. 144 项设计集实际结果

| 组 | 项 | QOI B | 798 基线 B | copy799 B | 节省 B | 变小 | 持平 | 变大 | 基线胜 QOI | 候选胜 QOI |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 旧 45 | 45 | 41,229,854 | 30,582,983 | 30,540,088 | 42,895 | 42 | 3 | 0 | 45 | 45 |
| 主组 61 | 61 | 9,683,346 | 7,640,489 | 7,560,182 | 80,307 | 60 | 1 | 0 | 61 | 61 |
| 补充 13 | 13 | 502,107 | 204,550 | 201,280 | 3,270 | 11 | 2 | 0 | 13 | 13 |
| 第十一轮 25 | 25 | 810,122 | 501,126 | 495,330 | 5,796 | 24 | 1 | 0 | 23 | 24 |
| **合计 144** | 144 | **52,225,429** | **38,929,148** | **38,796,880** | **132,268** | **137** | **7** | **0** | **142** | **143** |

- 逐项：`actual_148.csv`（144+4；字段含 qoi/base/copy/saved/delta/胜负/各 SHA/回环标志），`actual_144.csv`，`stream_sha256.csv`。
- 与审阅 `review-rate12/copy799/actual.csv` 对账：144 行 9 字段（item,group,qoi,base,copy,saved,delta,copySHA,roundtrip）**0 差异**（`reconcile.txt`）。
- 所有 148 条基线编码流 SHA/bytes 与本轮重编 798 的记录（rgba11 comparison b8、r11/r12 actual CSV）逐项一致；148 raw 重读尺寸/SHA 与 tracked manifest 全部一致。
- r11a10：base 1672、copy 1625、QOI 1588（+37 vs QOI，省 47）；r11a23：base 798、copy 690、QOI 701（−11 vs QOI，省 108）。

## 4. 第十二轮新 4 项（单列，不混 144）

| 项 | 类别 | 尺寸 | QOI B | 798 基线 B | copy799 B | 节省 B | 对 QOI |
|---|---|---|---:|---:|---:|---:|---:|
| r12n00 | natural_cutout | 110×110 | 27,386 | 21,686 | 21,580 | 106 | −5,806 |
| r12n01 | natural_cutout | 400×301 | 219,724 | 125,203 | 125,076 | 127 | −94,648 |
| r12n02 | texture_material | 1024×512 | 1,231,682 | 658,561 | 658,151 | 410 | −573,531 |
| r12n03 | texture_material | 1024×512 | 865,048 | 650,616 | 650,264 | 352 | −214,784 |
| **合计** | | | **2,343,840** | **1,456,066** | **1,455,071** | **995** | 4 胜/0 平/0 负 |

- 4 项 raw 为 newdata12 恢复至 ignored `build-round12-newdata/raw/r12n00..03/`，SHA 与 r12_items.csv 全对；4 项与 144 分开统计，不用于设计集总数。
- 4 项流 SHA/字节在 `new4_actual.csv` 与 `stream_sha256.csv`；审阅 144 未覆盖本轮新 4 项的历史结果只作基线对账，不混入旧 144。

## 5. 回环、兼容与状态审计

- 完整 QNC2 实际流 148 项：候选流由原版 798 解码 **148/148** 回 raw；候选自身解码 **148/148**；基线流由候选解码 **148/148**；独立变体流由原 798 与自身解码 **148/148**；所有候选/基线 header flags=0x24、format=RGBA。
- 旧 873（c99ref11）差分：C 同一进程连接 873/798/copy/indep 四实现，在全部边界与 fuzz 合成用例上 base==old873（798 为验证后的等价简化基线）、indep==copy、copy<=base；RGB/行字节>49152/首行等保持 RUN 的用例 base==copy 逐字节相等；目标/负向用例四实现状态一致。873 实际 148 项未另跑 CLI；实际 148 项的旧基线差分由 c99ref12（798）完成。
- 独立 bit 级 oracle（tests/stream_oracle.py，自写解码器，非 C 代码）：候选 148/148 与基线 148/148 解码逐字节等于 raw，CRC/padding 均正确；**143 项**含策略替换，策略 COPY_UP 组 **287,126**；段长≤3 但因任一组不匹配上一行而回退 RUN **64,013** 段；逐段对照「1–3 全部匹配→COPY_UP，≥4 或任一不匹配→RUN，256 组分块」违规 **0**；`oracle_summary.json`/`oracle_stats.csv`。
- oracle craft 负向（ignored negative_streams/）：首行 COPY_UP（8×1）四实现 decode=ERR_PREFIX(14)；12289 宽（row=49156>49152）第二行 COPY_UP 四实现 ERR_PREFIX(14)；非零 padding（real_icon_answer，pad 4 bit）四实现 ERR_PADDING(11)；三者 parse 均 OK，状态一致；`negative_crafted.json`。

## 6. 边界与合成验证（C 同进程四实现）

`tests/boundary.c` 总 **25,023** 用例，失败 **0**（`logs/boundary_run.log`，逐用例 CSV 在 ignored `boundary_cases.csv`）：

- RGBA 行宽 **1..12296 全量**（每宽 6 行结构化模式，覆盖行首 RUN、1–4 组运行、部分不匹配回退、尾组）；w=12289..12296 行字节>49152 时 base==copy 逐字节相等；w=12288（row=49152）保持策略。
- RGB 行宽 **1..12296 全量** 加 16384/16385（row=49152/49155），base==copy==indep==old873 全部逐字节相等（RGB 不受策略影响）。
- 首行 y=0（8/16/…/64 宽，仅一行）：base==copy，且四解码器/往返通过。
- 运行长度 L=1..6 完整组，无尾/2 像素尾：L≤3 候选与基线流不同且 copy<=base，L≥4 流相同；全回环。
- 256 组分块：2048 px（256 组）相同；2056（257 组）与 2064（258 组）在 256 组 RUN 后把余 1/2 组改为 COPY_UP，流不同且往返。
- 段内部分不匹配回退 RUN：32 宽（3 组运行第 3 组不匹配）、24 宽（3 组仅首组匹配）、16 宽（2 组第 2 组不匹配）均 base==copy；对应全匹配 16/24 宽用例候选流不同。
- 状态专项：64×6，含重复色、同 RGB 不同 A（hint/REF17）、跨行 RUN 后的 INDEX/INDEX2/GW/MASK 状态；四实现全回环、base==old873、indep==copy。
- 400 个确定性随机结构化用例（宽度 1..260、高 1..10，RGBA/RGB 混合，强制行首运行与尾像素）：全回环、copy<=base、indep==copy、base==old873。
- 每个用例均校验：四编码器返回 OK；indep==copy；base==old873；copy<=base；copy 流经原 798 与候选解码回 raw；完整子集经四实现交叉解码。

## 7. 负向/截断/CRC/API/分配失败/Sanitizer

- `tests/negative.c` **1,519** 检查全部通过（`logs/negative_run.log`）：
  - header flags 0..255 四实现枚举：仅 0x00/0x24/0x01/0x15 接受，其余 ERR_FLAGS；接受时 format/flags/header_size 正确；状态四实现一致。
  - encode format 0..8 × flags {0,1,2,0xFFFFFFFF} 与 fmt=0xFFFFFFFF：四实现返回一致且符合规则（fmt>3 ERR_FLAGS，非法 flags ERR_FLAGS，YUVA 需 flags=1，其余需 0）。
  - 5 条代表流（RGBA 8×2/16×2/64×4、RGB 9×3/37×3）的所有/抽样截断前缀、单字节翻转：四实现 decode 状态全等且非 OK；CRC 尾字节翻转必须 ERR_CRC；错误 out_format 返回 ERR_ARG，正确 out_format 成功；header 短读/坏 magic/旧 magic 等一致。
  - 自造首行 COPY_UP 流四实现 ERR_PREFIX；状态与解析一致。
- `tests/failalloc.c`（malloc/realloc 注入，仅影响 header 实现）：基线/候选/独立三构建全部 PASS。对 encode 每个分配点逐一失败：返回 ERR_CAPACITY 且不泄漏、不产出半成品；decode 输出 malloc 失败返回 ERR_CAPACITY、*out_pixels=NULL；成功路径恢复。
- ASan/UBSan（`-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer`，ASAN_OPTIONS=detect_leaks=1:halt_on_error=1，UBSAN_OPTIONS=halt_on_error=1）：构建零告警；boundary fast 子集 **271/271**、negative **1,519/1,519**、failalloc 三构建 PASS，日志无 sanitizer 报告（`logs/asan_*.log`）。
- 时序说明：ASan 批次在 lead 的 perf13 静默窗口通知到达前已启动并在通知到达前后完成退出；收到通知后核查无残留进程并停止后续编译/测试。若该短窗口与 perf13 计时重叠，由 lead/perf13 决定剔除或复测；本报告不引用 ASan 作任何性能结论。

## 8. 性能边界（不在本轮作结论）

- 本轮未测吞吐/指令数/内存访问，不作任何速度比较。性能最终计时结论只归 perf13；已向其提供稳定候选、实际流与显式 CLI 调用。
- 仅静态说明：策略在每个 RGBA 完整组上增加一次 8×4=32 字节与上一行的比较（基线只在变化组做 up 检查），并多一个 copy 状态；是否影响编码吞吐由 perf13 同输入、同输出的计时判断。
- 共享给 perf13 的路径：候选 `research/qoi-next/copy799/qoi_next.h` + `qnref.c`；参考二进制 ignored `bin/qoi-next-research/build-copy799/bin/qnref_{base,copy}`；实际流 `bin/qoi-next-research/build-copy799/streams/{base,copy}/<id>.qnc2`；逐项 `actual_148.csv`/`stream_sha256.csv`。CLI：`qnref_copy encode rgba <w> <h> <raw> <out>`。

## 9. 规范 §3.4 草案（未改正式规范）

- `QNC2-spec-3.4-copy799.md`：拟新增段落与不变项/位成本说明。
- `spec_3_4_copy799.patch`：以 `research/qoi-next/qnc2-spec12/QNC2-spec.md` 第 109 行为上下文的单 hunk 插入（只改编码器 E 规则，解码 D 不变）；未应用、未覆盖正式源文/PDF/HTML。合入与否由 spec13/lead 决定；若合入须重建派生 PDF/HTML 并复核打印公式。
- 草案核心：RGBA 的 pending RUN 段（changes==0 完整组）记录 all_up；flush 时 L=1..3 且 all_up→L 个 COPY_UP；否则 RUN；256 组仍先 flush RUN；y=0、row>49152、任一不匹配、L≥4、RGB 保持 RUN；changes>0 的 equal_up COPY_UP 规则不变；不逐图选择；不新增 opcode。

## 10. 交付物与复现

- 候选与来源：`qoi_next.h`、`qnref.c`、`copy.patch`（从 review copy 复制保留）、`make_indep.py`、`indep/`（qoi_next.h、qnref.c、indep.patch、count_lines.py）。
- 结果：`actual_148.csv`、`actual_144.csv`、`new4_actual.csv`、`stream_sha256.csv`、`summary.json`、`reconcile.txt`、`oracle_summary.json`、`oracle_stats.csv`、`negative_crafted.json`、`REPORT.md`、`QNC2-spec-3.4-copy799.md`、`spec_3_4_copy799.patch`。
- 脚本：`run_actual_148.py`（148 实际编码/解码/对账）、`tests/stream_oracle.py`（独立 bit 级解码/策略审计/负向 craft）、`tests/boundary.c`、`tests/negative.c`、`tests/failalloc.c`、`tests/status.c`、`tests/impl_{base,copy,indep,873}.c`。
- ignored：`bin/qoi-next-research/build-copy799/{bin,streams,logs,audit,boundary_cases.csv,negative_streams}`；编译命令（WSL、worktree 根）：`gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror research/qoi-next/copy799/qnref.c -o build-copy799/bin/qnref_copy`；实际对账：`python3 research/qoi-next/copy799/run_actual_148.py`；oracle：`python3 research/qoi-next/copy799/tests/stream_oracle.py`。
- 预算与来源核对：`research/qoi-next/copy799/count.txt`（799/854，模块 29/66/274/303/127）；步骤与决策记录并入本报告。

## 11. 风险与未决

- 规范状态：本策略目前只是候选编码选择；若未合入规范 §3.4，只能称实验编码器，不能称规范编码。解码器始终接受 RUN 与 COPY_UP 两种合法形式，旧流无需迁移。
- 数据边界：144 项是设计集（历史已用），新 4 项是小样本照片抠图/天文贴图，不冒充新留出，不可外推总体。
- 873/798：选定 798 为当前四布局正式基线；873 仅作合成/负向差分与历史对照，未声称 873 对 148 实际流逐条重跑。
- 性能：新增比较的吞吐代价未在本任务测量，须等待 perf13 最终计时；不得把本报告字节节省与速度混用。
- 其他：Alpha 载荷未冻结；本任务只覆盖 RGBA 短 RUN 策略；未做 SIMD/CUDA/产品替换。
