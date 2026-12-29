# tools18 REPORT：count_lines18.py 正常格式化与零逗号串行硬检器

- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`。
- 写入范围：仅 `research/qoi-next/tools18/`；未修改其他目录，未 git add/commit/stage。
- 交付：[count_lines18.py](count_lines18.py)、[test_count_lines18.py](test_count_lines18.py)、本报告、[README.md](README.md)、[results/](results/) 下的三份参考文件输出与 clang-format 探针。
- 环境：Windows Python 3.10.11；WSL 默认发行版 Arch Linux（内核 6.18.58.1-microsoft-standard-WSL2）。未启动正式静默窗口；本报告不是最终性能验收。

## 1 结论摘要

1. `count_lines18.py` 实现 counted 口径（沿用 c99ref15：去注释后非空非纯注释，预处理行计入）、按 marker 的模块统计、物理行/bytes/分号/行宽统计，以及 **顶层逗号运算符串联语句** 检测；默认即硬检，7 项全过 exit 0，否则 exit 1。支持多文件参数、`--json`、`--max-excerpts`（上限 50）、`--clang-format`。
2. 实测（三份历史文件均 FAIL，符合预期）：
   - **c99ref17/qoi_next.h**：counted **1172**、分号 **945**、bytes **66502**、>120 行 1、>140 行 0、3+ 分号行 0；**逗号串行 169 条语句 / 281 个顶层逗号运算符**。counted/分号/bytes/逗号串行 4 项 FAIL。
   - **c99ref16/qoi_next.h**：counted **724**、分号 **1306**、bytes **65726**、>120 行 181、>140 行 125、3+ 分号行 172；**逗号串行 0**。压行但无逗号串联，验证检测器无误报。
   - **c99ref17/results/qoi_next_stageAB.h**：counted **1648**、分号 **1019**、bytes **73220**、>120 行 40、>140 行 11、3+ 分号行 0；**逗号串行 183 条语句 / 305 个逗号运算符**。
3. **关于任务书“约 380 条”**：按语义定义，ref17 的逗号串联语句是 **169 条**（281 个逗号运算符），不是 380。380 与 c99ref17 REPORT §8 的“目标需再减 ~380 行”一致；把逗号子句拆开后新增 281 条语句，再把 85 行“2 条语句/行”各行拆开新增 85 条，**隐藏的额外语句共 366**，与 ~380 接近。本工具同时输出 `hidden_extra_statements_if_one_per_line=366`，硬门禁仍按“逗号串联语句=0”判定。若把 380 作为逗号检测阈值会误判语义，未采用。
4. WSL **没有 clang-format**：`which clang-format`、`command -v clang-format` 均退出 1，`clang-format --version` 退出 127，`/usr/lib/llvm-*/bin/clang-format` 无匹配；Windows PATH 也没有，仓库无 `.clang-format`。`--clang-format` 探测不到时明确报告并回退静态检查。格式化模式已实现并用 mock 单测覆盖成功/失败路径，但本机无真实 binary 可实跑。
5. 单测 24 项全过（见 [results/test_run.txt](results/test_run.txt)）；对 ref16/17/stageAB 的 counted/行宽/模块/逗号数做固定回归断言。

## 2 用法

```sh
# 默认审计 ../c99ref17/qoi_next.h；任意文件可作位置参数（可多个）
python research/qoi-next/tools18/count_lines18.py [FILE ...]

# 机器可读；单文件输出对象，多文件输出数组
python research/qoi-next/tools18/count_lines18.py --json research/qoi-next/c99ref18/qoi_next.h

# 可选：探测 clang-format 并格式化到临时目录后重新审计；不可用则回退静态检查
python research/qoi-next/tools18/count_lines18.py --clang-format research/qoi-next/c99ref18/qoi_next.h
python research/qoi-next/tools18/count_lines18.py --clang-format --clang-format-style LLVM FILE

# 违规摘录默认最多 50 条，可调低
python research/qoi-next/tools18/count_lines18.py --max-excerpts 20 FILE

# 回归测试
python -m unittest -v research/qoi-next/tools18/test_count_lines18.py
```

退出码：`0` 所有输入文件硬检通过；`1` 至少一项 FAIL；`2` 文件不存在。默认文件为 `../c99ref17/qoi_next.h`。所有输出只读输入，不写工作区（`--clang-format` 只在系统临时目录写格式化副本并随即删除）。

硬门禁（7 项，全过才 exit 0）：

| 检查 | 阈值 |
|---|---:|
| counted lines | ≤ 800 |
| semicolons | ≤ 800 |
| file bytes | ≤ 44 × 1024 = 45056 |
| 顶层逗号串联语句 | = 0 |
| > 140 字符行 | = 0 |
| > 120 字符行 | ≤ 10 |
| ≥ 3 语句/分号行 | = 0 |

分号阈值按本轮任务要求为 **800**（比 c99ref17 旧脚本的 850 更严）。

## 3 计数与检测口径

- **counted lines**：`strip_comments` 后用空格保留偏移/换行地去掉 `//` 与 `/* */`（字符串/字符字面量内不剥），剩余含任意非空白字符的行计数；预处理行、typedef、表、声明、宏定义、校验都计入。与 c99ref15/c99ref17 同口径；ref16=724、ref17=1172、stageAB=1648 与旧脚本一致。
- **physical lines**：`len(text.split('\n'))`（与 c99ref15/16/17 一致，末尾换行后的空元素也计入）；**bytes** 为磁盘原始大小；**行宽**为原始物理行字符数（含注释/预处理，与 ref17 脚本一致）。
- **semicolons**：comment-stripped 源中 `;` 计数，忽略字符串/字符字面量内容；包含预处理宏体内的分号。ref16 的 1306 包含其多行宏 `QN_RQ_CLOSE` 内的分号；ref17=945 与旧脚本一致。
- **≥3 语句/分号行**：每个物理行上“语句结束分号”数 ≥3。`for(...)` 头内分号通过括号栈识别并排除；字符串/字符字面量内分号忽略；预处理行（含续行）整体空白化后不参与；全局声明行的分号计入（与 ref17 旧脚本一致）。ref17/stageAB 为 0；ref16 为 172。
- **顶层逗号串联语句**：函数体 block 内、括号/方括号深度为 0 的表达式语句中出现逗号运算符。一个语句含多个顶层逗号仍计 1 条语句，同时统计逗号个数；跨行语句按首条逗号行号标记并给出起止行与摘录；摘录最多 50 条，JSON 同时给 `comma_violations_total` 与截断标记。
- **packing audit（辅助信息，非硬门禁）**：统计“2+ 语句/行”的行数、多出的语句数，以及 `hidden_extra_statements_if_one_per_line = 顶层逗号运算符数 + 多出的分号语句数`。用于与 ref17 的“~380 行”目标对账。

### 3.1 逗号解析算法

1. 去注释（保留长度和换行）→ 预处理指令及续行替换为空格（保留位置/行号）→ 词法切分（标识符/数字/字符串字符字面量/多字符运算符）。
2. 维护花括号上下文栈：`global`、`block`、`aggregate`（struct/union）、`initializer`（enum/花括号初始化列表/复合字面量）。遇到 `{` 依据当前语句前缀分类：
   - 语句首为 `if/else/for/while/do/switch` → block；
   - 前缀含 `struct/union/enum` 且无 `=`、无 `)` → aggregate（结构体字段、枚举值）；
   - 前缀顶层有 `=` → initializer（数组/结构初始化列表、enum 带赋值）；
   - 参数表/函数定义后的 `{` → block；
   - 其余默认 block。
3. 仅在栈顶为 `block` 时检查深度 0 的逗号，并用语句起始 token 序列判断是否为声明：跳过存储/类型限定符与 `struct/union/enum`、标准类型关键字；typedef 风格类型（如 `QnPlan *pl`、`uint64_t a`）按“标识符后跟 `*` 或标识符”识别为声明，整条语句的逗号都视为多声明符分隔符。控制关键字开头（`return/if/for/...`）及表达式形式开头均不按声明处理。
4. 逗号在 `()`/`[]` 深度 >0 时一律不判为串联语句，因此自动排除函数调用/参数、`for(...)` 头、下标等；`for` 头内分号另由括号栈排除。
5. 标签 `label:` 与 `case/default ...:` 在深度 0 处重置语句起点，避免把标签后的表达式误并入声明。
6. 每个语句在顶层 `;` 或 block 结束时收尾，输出首个逗号行号、语句起止行、该语句顶层逗号数与压缩空白后的源码摘录。

### 3.2 有效性验证（防误报/防漏报）

- **ref16**：全文件括号/方括号深度 0 的逗号共 366 个，全部来自枚举、struct 字段、多声明符、数组初始化等；检测器命中 **0**，说明这些合法分隔符被正确排除。其 3+ 分号行 172、>120 行 181、>140 行 125 同时说明“压行”旧规避方式会被其它门禁抓住。
- **ref17**：深度 0 逗号共 741 个 = **281 个表达式顶层逗号运算符** + 460 个声明/枚举/struct/初始化分隔符（工具未计）。281 个逗号分布在 **169 条语句**；示例：line 77（3 逗号）、84（6）、87（2）、91（2）、94（1）、110（1），完整清单见 [results/ref17_qoi_next.txt](results/ref17_qoi_next.txt)（前 50 条）和 [results/ref17_qoi_next.json](results/ref17_qoi_next.json)。
- **stageAB**：深度 0 逗号 719 = **305 个表达式逗号运算符** + 414 个合法分隔符；**183 条语句**。示例 line 82、96、101、107、112、140。
- 对括号分组内逗号运算符的专项扫描（识别非调用括号）在 ref16/ref17 中为 **0** 个，故 ref17 的 281 已是该文件全部顶层/分组逗号运算符；不存在因括号跳过造成的漏检。
- 单测覆盖 11 个正例、21 个反例（多声明符、初始化列表、enum、struct、typedef、函数指针、函数实参、for 头、字符串/注释、宏、复合字面量、struct 返回值函数体内逗号等）、跨行语句、花括号嵌套、标签/case、3+ 分号、模块 marker、硬检通过样例、50 条截断、clang-format 回退与 mock 格式化路径，以及 ref16/17/stageAB 固定回归值。

## 4 实测结果

### 4.1 主指标

| 指标 | 阈值 | c99ref16 | c99ref17 | stageAB |
|---|---:|---:|---:|---:|
| physical lines | — | 772 | 1189 | 1665 |
| counted lines | ≤800 | **724** | **1172** | **1648** |
| file bytes | ≤45056 | 65726 | 66502 | 73220 |
| semicolons | ≤800 | 1306 | 945 | 1019 |
| max line chars | ≤140 | 346 | 126 | 261 |
| >120 字符行 | ≤10 | 181 | 1 | 40 |
| >140 字符行 | =0 | 125 | 0 | 11 |
| ≥3 语句/分号行 | =0 | 172 | 0 | 0 |
| **逗号串联语句** | **=0** | **0** | **169** | **183** |
| 顶层逗号运算符个数 | — | 0 | 281 | 305 |
| 2+ 语句/行 的行数 | — | 274 | 85 | 0 |
| 隐藏额外语句（一行一条口径） | — | 683 | 366 | 305 |
| **硬检结果** | PASS | **FAIL** | **FAIL** | **FAIL** |

### 4.2 模块计数（5 模块 marker 集，三文件全部匹配）

| 模块 | c99ref16 | c99ref17 | stageAB |
|---|---:|---:|---:|
| api_declarations | 33 | 63 | 65 |
| swar_block_codec | 162 | 269 | 460 |
| rgb_rgba | 265 | 465 | 630 |
| yuv_planar | 213 | 314 | 419 |
| container_api | 51 | 61 | 74 |
| **合计 counted** | **724** | **1172** | **1648** |

marker 文本沿用 c99ref17/count_lines.py：`/* ---- shared 64-bit SWAR helpers`、`/* ---- RGB24 / RGBA32`、`/* ---- I420 / YUVA420P`、`/* ---- QNC3 container and public API`；首个模块从第 0 行起。脚本也保留 c99ref15 的旧 marker 集自动识别；都不匹配时只报总数。

### 4.3 逐项 PASS/FAIL

| 检查 | c99ref16 | c99ref17 | stageAB |
|---|---|---|---|
| counted ≤800 | PASS (724) | FAIL (1172) | FAIL (1648) |
| semicolons ≤800 | FAIL (1306) | FAIL (945) | FAIL (1019) |
| bytes ≤45056 | FAIL (65726) | FAIL (66502) | FAIL (73220) |
| 逗号串联 =0 | PASS (0) | FAIL (169) | FAIL (183) |
| >140 行 =0 | FAIL (125) | PASS (0) | FAIL (11) |
| >120 行 ≤10 | FAIL (181) | PASS (1) | FAIL (40) |
| ≥3 分号行 =0 | FAIL (172) | PASS (0) | PASS (0) |

三份输入均按预期退出 1；报告文本末行记录了 `EXIT=1`。结论：**c99ref17 的“正常格式化”仍用逗号串联规避单行 ≥3 分号检查**（旧脚本 0 行 ≥3 分号、0 行 >140，但新检测器抓到 169 条），c99ref16 虽压行更严重但无逗号串联，适合作为“无逗号但超宽/超分号”的对照。c99ref18 硬门禁应同时通过全部 7 项，不能只过旧脚本的 ≥3 分行与列宽检查。

### 4.4 与“约 380 条”的对账

- 语义定义下 **169 条逗号串联语句**，涉及 **281 个逗号运算符**；均不是 380。
- ref17 REPORT §8 明确写“目标需再减 ~380 行（含分号 95 个）”，380 是 **减少 counted 行的目标量**。
- 若把隐藏语句全部还原到独立行：281 个逗号子句拆开 = +281 条语句；85 行含 2 条分号语句的行拆开 = +85 条，共 **366 条**，接近 380。工具将该口径输出为 `hidden_extra_statements_if_one_per_line=366`（JSON/文本均有），可作为压行程度参考，但**不代替**零逗号串联硬门禁。
- 若期望的“380”另有独立统计脚本，建议把其定义发回；本工具可按明确口径扩展字段，但不会把声明/枚举/初始化分隔符算作违规来凑数。

## 5 clang-format 可用性

探针证据：[results/clang_format_probe.txt](results/clang_format_probe.txt)；回退 JSON：[results/clang_format_fallback_ref16.json](results/clang_format_fallback_ref16.json)。

| 探测 | 结果 |
|---|---|
| Windows `shutil.which("clang-format")` | `None` |
| WSL `which clang-format` | exit 1：`which: no clang-format in (...)` |
| WSL `command -v clang-format` | exit 1，空输出 |
| WSL `clang-format --version` | exit 127：`clang-format: command not found` |
| WSL `ls /usr/lib/llvm-*/bin/clang-format` | exit 2，无匹配 |
| WSL 从 stdin 运行 `clang-format --style=LLVM` | exit 127，输出 0 bytes |
| 仓库 `.clang-format` | 无 |

因此本轮采用**静态检查**；`--clang-format` 在 ref16 上实测回退：`audited=original source (clang-format unavailable/failed)`，其余 7 项检查结果与普通模式一致，退出 1。

已实现逻辑（若以后 WSL/PATH 出现 clang-format）：
- 探测：Windows 通过 `wsl.exe bash -lc` 执行 `which clang-format` / `command -v clang-format` 并取 `--version`；POSIX 用 `shutil.which`。
- 可用时：将源文件内容通过 stdin 交给 `clang-format --style=<style>`（默认 LLVM，WSL 分支用 shlex.quote），写入系统临时目录的同名副本，对副本重新计行/检测并输出 `audited=clang-format temp copy`、`version`、`path`、`formatted_in_temp=true`，随后删除临时目录；源文件不被修改。
- 不可用/失败：保留 `available=false`、`note`、`formatted_in_temp=false`，继续对原文件静态检查，退出码仍由 7 项硬检决定，不会因缺工具而假 PASS。
- 单测用 mock 覆盖真实 binary 成功与失败两条路径；本机未能实跑真实 clang-format。
- 限制：clang-format 只改空白/换行，不会拆分逗号运算符或删除语句，因此“格式化后”仍必须跑零逗号/预算/宽度门禁；默认 LLVM style 且无仓库 `.clang-format`，格式化结果可能与项目手工风格不同，不能作为风格规范。

## 6 限制与已知盲区

1. **括号内逗号运算符不检测**：`x = (a, b);` 的分组括号、`a[i, j]` 下标内逗号按嵌套分隔符跳过；当前 ref16/ref17 中分组括号逗号运算符实测为 0。若 c99ref18 出现此类规避，需要扩展为区分调用实参与分组括号（或直接人工禁止括号内逗号表达式）。
2. **宏不展开**：预处理指令整体空白化；宏体内逗号/分号不算逗号串联与 3+ 分行（总分号仍计入）；宏展开后生成的逗号串联无法静态发现。应约定不在宏里生成逗号链语句。
3. **声明启发式**：语句以“标识符 + 标识符”或“标识符 + `*`”开头时按声明处理（如 `QnPlan *pl`、`uint64_t a`）；若真出现表达式 `a * b, c = d;` 会被误当声明漏报。C 语法在不查 typedef 表时本身有歧义；当前三份文件未出现该形态。
4. **不是完整 C 解析器**：不展开预处理器条件，不验证语法合法性；注释剥离与字面量扫描按 C99 常见写法处理；不识别 K&R 旧式函数定义/奇怪宏控制器。设计目标是审计本项目单头文件正常格式化风格，已在 24 项单测中覆盖常见构造。
5. **统计口径**：physical 行含末尾空元素；bytes 是磁盘原始字节；行宽含注释和预处理行；分号含预处理宏体；≥3 分号行排除预处理行与 for 头；逗号串联按语句而非逗号个数计数（两个数都输出）。
6. **硬阈值固定为本轮任务**（counted 800、分号 800、bytes 45056、>120 10、>140 0、逗号串联 0、3+ 分号行 0）；没有提供自定义阈值选项，避免硬门禁被命令行放宽。
7. **JSON 只输出前 50 条违规**，完整条数看 `comma_violations_total`；需要全部行号时可调大 `--max-excerpts` 仅限 0–50，或从源码行号定位/扩展报告。当前文本报告和 JSON 都记录了截断标记。

## 7 对 c99ref18 的集成建议

```sh
# 硬门禁：格式化后的 qoi_next.h 必须 0 退出
python research/qoi-next/tools18/count_lines18.py research/qoi-next/c99ref18/qoi_next.h
```

- 将命令接入 c99ref18 的 `check.sh`/`build.sh`，与旧 `count_lines.py` 并存；退出码 1 阻断。
- 目标 ≥ 本工具 7 项全过；当前历史文件 ref16/17 均不满足，不要修改历史文件，只在新目录达标。
- 若代码仍需超 44 KiB 或 800 分号，应结构化精简，不要用两语句/行、逗号串联、括号分组逗号或宏体逗号链规避；本工具已覆盖前三种中的分号/逗号两类，括号分组与宏展开见限制。
- 复测：`python -m unittest -v research/qoi-next/tools18/test_count_lines18.py`（24 项，固定引用 ref16/ref17/stageAB 数值）。

## 8 交付文件

| 文件 | 说明 |
|---|---|
| [count_lines18.py](count_lines18.py) | 审计/硬检工具，唯一实现；stdout 文本或 JSON |
| [test_count_lines18.py](test_count_lines18.py) | 24 项单元 + 历史文件回归测试；`python -m unittest -v ...` |
| [README.md](README.md) | 简明用法与结果速查 |
| [REPORT.md](REPORT.md) | 本报告（口径、实测、限制、对账） |
| [results/ref16_qoi_next.txt](results/ref16_qoi_next.txt) / [.json](results/ref16_qoi_next.json) | ref16 完整输出（含前 50 条逗号违规占位/无） |
| [results/ref17_qoi_next.txt](results/ref17_qoi_next.txt) / [.json](results/ref17_qoi_next.json) | ref17 输出；txt 含 50 条违规摘录与 EXIT=1 |
| [results/stageAB_qoi_next.txt](results/stageAB_qoi_next.txt) / [.json](results/stageAB_qoi_next.json) | stageAB 输出；txt 含 50 条摘录与 EXIT=1 |
| [results/clang_format_probe.txt](results/clang_format_probe.txt) | WSL/Windows clang-format 探测与回退实测 |
| [results/clang_format_fallback_ref16.json](results/clang_format_fallback_ref16.json) | `--clang-format` 不可用回退的 JSON 证据 |
| [results/test_run.txt](results/test_run.txt) | 24 项单测全文输出 |
