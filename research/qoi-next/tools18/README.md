# tools18：QOI Next 第18轮格式化与零逗号串行硬检

本目录交付 `count_lines18.py`：沿用 c99ref15 的 counted 口径统计核心源码行数/分号/字节/行宽，并按模块拆分；新增 **顶层逗号运算符串联语句** 检测，用作 c99ref18 及后续轮次的硬门禁。详见 [REPORT.md](REPORT.md)（口径、算法、实测、限制、与“~380 条”的对账）。

## 快速用法

```sh
# 默认审计 c99ref17/qoi_next.h；传入一个或多个文件路径
python research/qoi-next/tools18/count_lines18.py [FILE ...]

# JSON（单文件输出对象，多文件输出数组）；违规摘录最多 50 条
python research/qoi-next/tools18/count_lines18.py --json FILE
python research/qoi-next/tools18/count_lines18.py --max-excerpts 20 FILE

# 探测 clang-format；可用时格式化到临时区后重审计，不可用则报告并回退静态检查
python research/qoi-next/tools18/count_lines18.py --clang-format FILE

# 单测 + 历史文件固定值回归（24 项）
python -m unittest -v research/qoi-next/tools18/test_count_lines18.py
```

退出码：**0 = 7 项硬检全过；1 = 至少一项 FAIL；2 = 文件不存在**。硬门禁：counted ≤800、semicolons ≤800、bytes ≤44×1024、逗号串联语句 =0、>140 字符行 =0、>120 字符行 ≤10、≥3 语句/分号行 =0（分号阈值本轮为 800，严于 ref17 旧脚本的 850）。

## 实测速查

三份历史文件均 FAIL（预期；历史文件未修改）：

| 指标 | 阈值 | c99ref16 | c99ref17 | stageAB |
|---|---:|---:|---:|---:|
| counted | ≤800 | 724 | **1172** | 1648 |
| semicolons | ≤800 | 1306 | 945 | 1019 |
| bytes | ≤45056 | 65726 | 66502 | 73220 |
| max line chars | ≤140 | 346 | 126 | 261 |
| >120 行 | ≤10 | 181 | 1 | 40 |
| >140 行 | =0 | 125 | 0 | 11 |
| ≥3 分号/语句行 | =0 | 172 | 0 | 0 |
| **逗号串联语句** | **=0** | **0** | **169**（281 个逗号运算符） | **183**（305 个） |

要点：

- **ref16 压行但合法**：counted 724、3+ 分号行 172、>140 行 125，但逗号串联 **0**，证明检测器不把枚举/struct/多声明符/初始化列表当违规。
- **ref17 抓到规避**：旧 count_lines.py 对 >120/≤140 列宽与 ≥3 分号/行给出 PASS，对 counted/分号给出 FAIL，但没有逗号串联检查；新工具检出 **169 条逗号串联语句 / 281 个顶层逗号运算符**（文本报告含前 50 条行号与摘录，JSON 含总数）。
- **与任务书“约 380 条”对账**：语义口径下是 169 条语句 / 281 个逗号；ref17 REPORT §8 的 “~380” 是其“还需减少的 counted 行数”目标。若把逗号子句与 85 行双语句全部拆成一行一条，隐藏额外语句共 **366**（281+85），工具以 `hidden_extra_statements_if_one_per_line` 输出，硬门禁不采用 380 阈值。
- **clang-format 不可用**：WSL Arch Linux 中 `which clang-format` / `command -v clang-format` 为空（exit 1），`clang-format --version` 报 command not found（exit 127），无 `/usr/lib/llvm-*/bin/clang-format`；Windows PATH 也无，仓库无 `.clang-format`。`--clang-format` 实测回退原文件静态检查并记录原因，详见 [results/clang_format_probe.txt](results/clang_format_probe.txt)。真实格式化路径已用 mock 单测覆盖，但本机未实跑 binary。

## 主要限制

- 括号内逗号运算符（`x = (a, b);`）与下标内逗号按嵌套分隔符跳过；当前 ref16/ref17 中此类分组括号逗号实测为 0。
- 预处理指令不展开；宏体内逗号/分号不计入逗号串联与 ≥3 分行，但宏体分号计入总 semicolons（ref16 的 1306 含其宏内分号）。
- 声明识别为词法启发式（`uint64_t a = 1, b = 2;`、`QnPlan *pl;` 等按声明排除）；极端歧义写法 `a * b, c = d;` 可能被当作声明漏报（三份参考文件未出现）。
- 统计口径：physical 行沿用 `split('\n')` 含末尾空元素；行宽含注释/预处理行；semicolons 忽略字面量内容，含预处理宏体；3+ 分行排除预处理行与 `for` 头。
- JSON 中违规摘录最多 50 条；完整数量见 `comma_violations_total`。单文件 JSON 为对象，多文件为数组。
- 未启动正式静默窗口；本工具只做静态计数/格式门禁，不替代性能与正确性验收。

## 文件

- [count_lines18.py](count_lines18.py)：实现（无第三方依赖，Python 3.6+）
- [test_count_lines18.py](test_count_lines18.py)：24 项测试
- [REPORT.md](REPORT.md)：完整报告
- [results/](results/)：三份历史文件的 txt/json 输出、clang-format 探针/回退 JSON、单测输出

集成建议：在 c99ref18 的 `check.sh`/`build.sh` 中加入 `python research/qoi-next/tools18/count_lines18.py research/qoi-next/c99ref18/qoi_next.h`，exit 1 即阻断。
