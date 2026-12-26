# YUVA11 报告：QNC2 0x15 四平面 gap8 稀疏残差实际码流

任务：共享 task-57（Timeline tree=`tree-63731d7c648bbd7a`）；分支 `feat-qoi-next`，起点/用户第十轮提交 `17a3a38`。本目录与 ignored `bin/qoi-next-research/build-yuva11/` 是唯一写范围；未 stage/commit，未改任何旧目录。

## 1. 结论摘要（先列实际结果）

**实际生成并回环了全部 119 条完整 QNC2 `0x15` 流；逐项实际字节数 == `review-rate10/rate.csv` 的 `all_gap8` 估算列，119/119，最大绝对偏差 0。** 实际总字节 **21,851,087 B**，对 QOY4 实际基准 **106 胜 / 13 负 / 0 平**。

| 子集 | 项数 | 实际胜/负/平 | 实际总字节 | QOY4 实际基准字节 | 实际−QOY4 | 第十轮实际 0x0D 字节 | 本轮实际−第十轮 |
|---|---:|---:|---:|---:|---:|---:|---:|
| old45（旧 45 设计集） | 45 | 41 / 4 / 0 | 14,249,964 | 19,733,097 | −5,483,133 | 14,340,714 | −90,750 |
| 主组 61（card 1 + expressions 28 + reaction_small 30 + ui_logo 2） | 61 | 53 / 8 / 0 | 7,409,028 | 7,559,906 | −150,878 | 7,783,116 | −374,088 |
| 补充 13（new_sysui_fresh） | 13 | 12 / 1 / 0 | 192,095 | 269,901 | −77,806 | 201,169 | −9,074 |
| **合计** | **119** | **106 / 13 / 0** | **21,851,087** | **27,562,904** | **−5,711,817** | **22,324,999** | **−473,912** |

- 三组目标全部命中：old45 41 胜 4 负总 14,249,964 B；主组 61 53 胜 8 负总 7,409,028 B 对 QOY4 7,559,906 B 省 150,878 B；补充 13 12 胜 1 负总 192,095 B；合计 106 胜 13 负总 21,851,087 B。
- 相对第十轮实际 `0x0D`：119 项中更小 116、相等 3、变大 0。相等的 3 项为 `syn_alpha_ramp`、`syn_flat_transparent`、`syn_flat_semitransparent`（两张纯色图无 gap8 块，常量行；`syn_alpha_ramp` 块有 gap8 但字节取整后总量恰同）。
- **数据边界**：旧 45 与第十轮新 74 **都是已用于选方案的设计集**，本轮 119 条实际验证只说明这些设计集上的逐字节结果，**不是新留出集**，不能据此宣称泛化或收敛。本轮没有引入新留出数据。
- **实际与估算严格分开**：上表的实际总字节来自本轮实际写出的完整 QNC2 流并 C++ 解码回环；`rate.csv` 的 `all_gap8` 是事先的码长估算，本报告只把它作为对照（本轮实际恰好逐项全等，最大偏差 0）。QOY4 列为 `rate.csv` 已有上游实际基准（`rate.ps1` 复算对齐），本轮未重新生成 QOY4 流。`all_packed`/`all_hybrid` 等仅估算，见 §4，未实现实际码流。
- **不写性能/SIMD/CUDA 结论**：本轮只做实际码流、回环、对账和边界验证，没有吞吐/耗时性能结论，也不涉及 SIMD/CUDA。

## 2. 交付物与位置

Tracked（本目录 `research/qoi-next/yuva11/`）：

- [FORMAT.md](FORMAT.md)：0x15 的位级规范、选择策略、错误码与校验顺序（lead 已确认错误分类）。
- 源码：[qn_yuva11.hpp](qn_yuva11.hpp)（C++17 单头）、[yuva11_tool.cpp](yuva11_tool.cpp)（CLI）、[yuva11_compare.cpp](yuva11_compare.cpp)（119 实际生成+对账）、[yuva11_legacy_compare.cpp](yuva11_legacy_compare.cpp)（旧 profile 回归）、[yuva11_py.py](yuva11_py.py)（独立纯 Python 解码器）。
- 测试/复跑：[yuva11_test.cpp](yuva11_test.cpp)、[verify_results.py](verify_results.py)、[legacy_check.py](legacy_check.py)、[make_manifest.py](make_manifest.py)、[build.sh](build.sh)、[run_all.sh](run_all.sh)。
- 结果：[results/comparison.csv](results/comparison.csv)（119 行逐项：subset、尺寸、raw/stream SHA256、payload 位数、实际字节、rate all_gap8、QOY4、胜负、第十轮 0x0D 字节、各块/gap8 计数、回环状态、流路径）、[results/summary.json](results/summary.json)（汇总）、[results/python_audit.csv](results/python_audit.csv)（独立 Python 逐项审计）、[results/tests_summary.json](results/tests_summary.json)、[results/legacy_summary.json](results/legacy_summary.json)、[results/legacy_regression.csv](results/legacy_regression.csv)、[results/actual_summary.txt](results/actual_summary.txt)、[results/streams.sha256](results/streams.sha256)、[results/raw.sha256](results/raw.sha256)、[results/SHA256SUMS.txt](results/SHA256SUMS.txt)；小日志 `results/{tests,legacy_check,verify}.log`。
- [REPORT.md](REPORT.md)：本报告；过程草稿已清理，结论与证据以报告/结果文件为准。

Ignored build（`bin/qoi-next-research/build-yuva11/`，只在此放 raw 无关的编译物/实际码流/旧回归流）：

- `yuva11_tool`、`yuva11_test`、`yuva11_compare`、`yuva11_legacy_compare`；`legacy/qnc2_tool_old`（未修改 container10 源码重编译）。
- `streams/<id>.qnc2`：119 条实际完整 QNC2 0x15 流（总计 21,851,087 B）。
- `legacy/streams_rowrun/<id>.qnc2`、`legacy/streams_base/<id>.qnc2`：从未修改旧源码重生成的旧 0x0D/0x05 实际流（用于不改义回归）。
- `compare_summary.txt`、`legacy_check.log` 等构建/审计输出。

原始 raw 仍只读引用既有 ignored 路径：旧 45 来自 `research/qoi-next/alpha9/items_alpha9.tsv` 的 `yuva420p` 列；新 74 来自 `bin/qoi-next-research/build-round10-newdata/raw/<id>/yuva420p.raw`。本轮未复制/改写这些 raw；其 SHA256 见 `results/raw.sha256` 与逐项 CSV。

## 3. 实际 119 条对账（实际码流）

### 3.1 实际对账口径

每条流：`yuva11_compare` 从 raw 用 syntax=2 编码（0x15），写出完整 QNC2（头+载荷+尾 CRC）；随后用 C++ `decode` 回环并与 raw 逐字节比较；`total_bytes` 取实际写出文件长度；`rate_all_gap8` 取 rate.csv 的估算字节。所有 119 条 `encode_status=OK`、`decode_status=OK`、`roundtrip_equal=1`。

- **实际 C++ 回环：119/119 通过。**
- **逐项实际字节 == rate.csv `all_gap8`：119/119，`max|delta|=0`，delta 总和 0。**
- 实际合计 21,851,087 B；rate all_gap8 合计 21,851,087 B；实际−rate = 0 B。
- 胜/负判定：`actual_bytes < qoy4_bytes` 为胜，`>=` 为负（本轮无相等项）。

### 3.2 13 个失败项分解（相对 QOY4，实际−QOY4 字节）

与 lead 给定清单完全一致（升序）：

| 项 | 子集 | 实际字节 | QOY4 实际基准 | 实际−QOY4 |
|---|---|---:|---:|---:|
| r10a31 | 主组61 | 12,096 | 12,083 | +13 |
| real_icon_ignore | old45 | 4,810 | 4,707 | +103 |
| r10a42 | 主组61 | 13,411 | 13,244 | +167 |
| r10a54 | 主组61 | 6,612 | 6,345 | +267 |
| r10a44 | 主组61 | 12,467 | 12,196 | +271 |
| r10u07 | 补充13 | 6,285 | 5,992 | +293 |
| r10a37 | 主组61 | 11,238 | 10,876 | +362 |
| r10a33 | 主组61 | 8,802 | 8,392 | +410 |
| r10a41 | 主组61 | 8,895 | 8,264 | +631 |
| r10a52 | 主组61 | 9,627 | 8,629 | +998 |
| real_icon_ribbon | old45 | 16,232 | 14,250 | +1,982 |
| real_icon_family | old45 | 19,762 | 15,913 | +3,849 |
| syn_icon_antialiased | old45 | 34,409 | 29,639 | +4,770 |

13 项全为实际字节严格大于 QOY4，无相等；old45 4 项、主组61 8 项、补充13 1 项。说明：这 13 项是本轮 gap8 候选逐块严格更短选择后的实际结果，不能据此宣称已收敛或超过 QOY4。

### 3.3 gap8 实际使用统计（来自实际流/编码统计，独立 Python 复核一致）

| 范围 | 使用 gap8 的项 | gap8 块数 | 完整块 | 短尾块 | LEFT 预测块 | UP 预测块 | 非零残差样本 |
|---|---:|---:|---:|---:|---:|---:|---:|
| old45 | 43 / 45 | 95,397 | 94,996 | 401 | 45,372 | 50,025 | 366,534 |
| 主组61 | 61 / 61 | 344,977 | 343,062 | 1,915 | 126,161 | 218,816 | 1,429,851 |
| 补充13 | 13 / 13 | 14,065 | 14,007 | 58 | 9,734 | 4,331 | 26,472 |
| **合计** | **117 / 119** | **454,439** | **452,065** | **2,374** | **181,267** | **273,172** | **1,822,857** |

仅 `syn_flat_transparent`、`syn_flat_semitransparent` 两条 0x15 流不含任何 gap8 块（它们全是常量行，走 CONST_RUN，总字节 26 B）；其余 117 条实际用了 gap8。短尾实际使用 2,374 块，证明短尾 gap8 实际路径被真实语料触发（不只在合成测试）。

## 4. 估算消融（仅 rate.csv 估算，不是实际码流）

下表 `estimated_total_bytes`/胜负数全部来自 `bin/qoi-next-research/review-rate10/rate.csv` 的估算列（`verify_results.py` 逐项复算汇总）。**`packed`/`hybrid` 以及仅 A 的 `A_gap8` 仅做估算对照，未生成本轮正式码流、没有加入 FORMAT、未实现；`all_gap8` 的估算已由本轮 119 条实际流逐项验证吻合。**

| 估算方案 | 估算总字节 | 估算胜 | 估算负 | old45 胜 | 主组61 胜 | 补充13 胜 |
|---|---:|---:|---:|---:|---:|---:|
| A_gap8（仅 A 平面 gap8，估算） | 22,162,194 | 70 | 49 | 41 | 18 | 11 |
| all_gap8（四平面 gap8，估算；本轮实际生成=逐项全等） | 21,851,087 | 106 | 13 | 41 | 53 | 12 |
| all_packed（四平面 packed，估算） | 21,595,798 | 105 | 14 | 41 | 54 | 10 |
| all_hybrid（四平面 hybrid，估算） | 21,701,314 | 106 | 13 | 41 | 55 | 10 |

解读边界：估算上 `all_packed` 总字节更小、主组61 多 1 胜但补充13 少 2 胜；`all_hybrid` 总字节介于两者、主组61 55 胜而补充13 10 胜。它们只是估算消融，**本轮不选为正式规范、不声称实际性能/实际字节**；正式新增仅 gap8（0x15）。

## 5. 验证证据

### 5.1 C++ 单元/边界/几何测试：203/203 断言通过

`bin/qoi-next-research/build-yuva11/yuva11_test`，见 `results/tests_summary.json` 与 `results/tests.log`：

| 类别 | 断言数 | 覆盖要点 |
|---|---:|---|
| gap8_cost | 17 | gamma 长度、gap8 body 成本、与 rate 成本口径；严格更短/平手保留旧模式、gap8 内 LEFT/UP 平手选 LEFT |
| gap8_bits | 29 | 手算位级完整流逐字节相等（首行 LEFT 双非零残差+尾零；末项非零无结束符）；短尾 gap8 胜出；旧 tag14 胜出不计 gap8 |
| gap8_selection | 25 | UP tie 保留旧 UP（成本 27=27）；UP 严格更短（27<35）；短尾 UP；全零完整块 RUN 优先级（4 块 RUN token / 2 块短 RUN） |
| gap8_nonminimal | 6 | 解码接受非最短全零 LEFT gap8（完整块 g=16、短尾 g=3），编码器不会选 |
| errors_gap8 | 13 | 首行 pred=1（full/tail）→ERR_PREFIX；inner<15 首行→ERR_PREFIX；u=0(full/tail)→ERR_GRAMMAR；g 跨块(full/tail)→ERR_RUN；gamma overlong k=17→ERR_RUN；RUN 入短尾/越行→ERR_RUN；旧 0x0D/0x05 嵌套/首行错误语义 |
| container | 44 | 非法/保留 flags→ERR_FLAGS；合法未实现→ERR_UNSUPPORTED；旧 magic→ERR_LEGACY；任意头前缀截断→ERR_TRUNCATED；零宽高→ERR_DIMENSIONS；ULEB 非最短/超限/需 4B；所有 proper prefix→ERR_TRUNCATED；尾随字节→ERR_TRAILING；CRC 尾/载荷翻转→ERR_CRC；补零非零（CRC 修正/未修正）→ERR_PADDING；容量/空指针/raw_len_out |
| streaming | 43 | 1/2/3/5/7/8/16/64 字节分片回环；UP gap8 分片；finish 提交；COMPLETE 后额外字节→ERR_TRAILING；截断 finish→ERR_TRUNCATED 不提交；gap8 u=0 流式→ERR_GRAMMAR 不提交 |
| geometry | 17 | W=1..65×H=1..5 共 325 组随机 raw × 3 syntax=975 次编码/解码全回环；plane_bits 和=payload_bits、长度公式、旧 syntax 无 gap8 计数；19×7 四平面互异+A 全分辨率显式回环 |
| api | 9 | 非法 syntax→ERR_ARG；零维/超 65536→ERR_DIMENSIONS；短输入→ERR_IO；单遍读调用次数/字节数=4 行读取/raw 大小 |

手算位级示例（详见 FORMAT §5）：W=16,H=1、Y=[100,0×15]、U/V/A=0 的 0x15 流与手工按 `0 | 1111 1 1111 0 | gamma(1)+200 | gamma(1)+199 | gamma(15) | 3×const` 组出的字节流完全相同：payload 69 bit→9 B，总 20 B。

### 5.2 独立纯 Python 解码器逐流审计：119/119 通过

`yuva11_py.py` 是只按 FORMAT 从零写的标准库解码器（不调用 C++），`verify_results.py` 用多进程对全部 119 条实际流解码：

- Python 解码成功 119/119；输出 raw 与只读原始 raw 逐字节一致 119/119；payload_bits 与 C++/CSV 一致 119/119。
- 每条流 SHA256 与 CSV 一致、raw SHA256 与 CSV 一致；逐项 gap8 块计数（总数/full/tail/left/up/nonzero_samples）与 C++ 统计/CSV 一致 119/119，汇总值即 §3.3。
- 该审计同时复算：总字节/分组总数/胜负数、13 失败项及差值、估算消融汇总、所有实际流与 round10 0x0D 字节比较；全部通过（`summary.json.checks.passed=true`，errors 为空）。逐项结果见 `results/python_audit.csv`。

### 5.3 旧 profile 不改义、版本边界与互拒（未修改旧源码）

因为工作树无旧编译物/旧实际流文件，本轮把只读的 `research/qoi-next/container10/qnc2_tool.cpp` 原样编译到 ignored `build-yuva11/legacy/qnc2_tool_old`，重新生成旧实际流；没有改旧目录/旧源码：

- 旧 `0x0D`：重生成 119 条，与已发布 round10 实际 CSV 的字节数和 payload 位数 119/119 一致；新编码器 syntax=1 输出与旧实际流逐字节相等 119/119；新解码器回环旧实际流并逐字节等于 raw 119/119；flags 全为 0x0D。
- 旧 `0x05`：重生成 119 条，与 round10 已发布实际字节/位数 119/119 一致；新编码器 syntax=0 与旧实际流逐字节相等 119/119；新解码器回环 119/119；flags 全为 0x05。
- 旧 container10 解码器对 119 条实际 0x15 流：全部 `parseHeader: ERR_FLAGS`（119/119），不静默按旧语法解释。
- 将 117 条含 gap8 的 0x15 流仅把 byte4 改为 0x0D 并重算全流 CRC：旧 0x0D 解码器拒绝 117/117（ERR_PREFIX 30、ERR_GRAMMAR 87），新解码器的 0x0D 分支也拒绝 117/117 且分类相同；因为旧 0x0D 把 ext1+inner15 视为嵌套非法。
- 无 gap8 的 2 条（两张纯色）改旗标 0x0D 后与旧 0x0D 实际流逐字节相同，旧/新 0x0D 解码器均可回环得到原 raw；这是旧 ROW RUN 语法的合法子集（未使用新码字），不构成对 0x15 的静默解释漏洞。

证据：`results/legacy_regression.csv`、`results/legacy_summary.json`、`results/legacy_check.log`。

### 5.4 错误分类（lead 已确认并写入 FORMAT §4.2）

gap8：gamma k>16→ERR_RUN（复用 ROW RUN readGamma）；g>块剩余→ERR_RUN；解码 8bit u==0→ERR_GRAMMAR；首行 pred=1 或 gap8 profile 下 ext1+inner<15→ERR_PREFIX；旧 0x0D ext1+inner15 沿用旧规则（非首行 ERR_GRAMMAR，首行 ERR_PREFIX）；截断→一次性 ERR_TRUNCATED/流式 finish ERR_TRUNCATED；尾随/补零/CRC 沿用 QNC2。解码端只拒结构非法、不强制最小码长（合法非最短 gap8 可解）；全零 LEFT gap8 语法合法但编码器不发出。以上均有 §5.1 对应用例实际通过。

## 6. 局限与未做事项

- 没有新留出集：old45、round10 new74 均为设计集；不宣称收敛/泛化。
- `packed`/`hybrid`/仅 A 的 gap8 只做 `rate.csv` 估算对照，未实现实际码流、未写入正式规范；本报告没有把它们当实际结果。
- 未做性能、吞吐、内存峰值、SIMD、CUDA 结论；没有改旧 `research/qoi-next/{rgba10,yuva10,container10,mem10,c99ref10,alpha9,yuv9}` 或旧结果。
- 未 stage/commit（按用户约束）；变更仅为 `research/qoi-next/yuva11/` 新文件与 ignored `build-yuva11/`。
- c99ref11 的 C99 独立对拍/verify11 审计属于并行任务；其最终结论如果在本报告落盘后返回，由 lead 汇总进总报告；本报告的证据为上述 C++ 双回环、独立 Python 解码、203 项测试与旧 profile 回归。

## 7. 复跑

```bash
# WSL，从工作树根执行；构建物/流/旧流只写 ignored build-yuva11
bash research/qoi-next/yuva11/build.sh
bash research/qoi-next/yuva11/run_all.sh
```

`run_all.sh` 依次：构建（含旧源码只读编译到 legacy）→ 203 项 C++ 测试并写 tests.log/tests_summary.json → 119 条实际编码/回环/对账（CSV、summary、streams）→ 旧 0x05/0x0D 回归与互拒（legacy_summary）→ 独立 Python 全量审计（summary.json、python_audit.csv、streams.sha256、raw.sha256）→ 生成 `results/SHA256SUMS.txt`。预期最终输出关键行：`actual_total_bytes=21851087 ... wins=106 losses=13 ties=0`、`python_decode_ok=119/119 raw_equal=119 payload_bits_equal=119`、`legacy_summary pass=True`。
