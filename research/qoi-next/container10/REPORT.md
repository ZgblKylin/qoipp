# container10 实测报告：QNC2 紧凑容器与 YUVA ROWRUN

第十轮 task-51（tree-c5b3dc507eab6ee3），基线 ac9996f。工作范围仅 `research/qoi-next/container10/` 与 ignored `bin/qoi-next-research/build-container10/`；未改 review-rate9、旧格式或其它 agent scope。所有数字均来自本目录实际原型编解码与真实流，未使用性能/SIMD/CUDA 结论。

## 0. 判定摘要

- **纯色 256×256 目标：通过（2/2）**。`syn_flat_transparent` 与 `syn_flat_semitransparent` 的 QNC2 ROWRUN 完整流均为 **26 B**，QOY4 为 34 B，满足 ≤33 B；同原型无 ROW RUN 的 QNC2 基线为 127/131 B，旧 QNA9 v2 为 146/150 B。
- **45 项透明回归集对 QOY4**：QNC2 ROWRUN **38 胜 / 0 平 / 7 负**（无 ROW RUN 基线 35/0/10；QNA9 v2 实际 34/0/11）。**全组逐流严格更小的硬约束仍未通过**（7 项失败，均保留）。该 45 项是已见过的回归集，不是新留出；不据此声称泛化。
- **普通流信令代价**：ROW RUN 相对无跨行扩展的同一 QNC2 基线，45 项中 38 小、4 平、3 大（各 +2 B）；合计 −2,699 B；去掉两个纯色样本后的 43 项合计 −2,493 B（36 小/4 平/3 大）。
- **正确性**：C++17 自测 5931 checks / 0 fail；独立 Python 校验 2342 checks 通过；45 项基线载荷与 yuva10 实际流 45/45 逐位一致；两种模式 45/45 回环。
- **状态**：QNC2 容器包络冻结为 v1 草案；`layoutflags=0x0D`（YUVA420P + ROW RUN）按 lead 指示作为正式核心候选，待 c99ref10 集成与 verify10 独立复核。C++17 原型只实现 YUVA 的 `0x05`/`0x0D`，未集成、未声明固定内存，也未实测 RGBA/RGB/I420 的 QNC2 封装。

## 1. 交付与复跑

| 类别 | 位置 | 说明 |
|---|---|---|
| 位级规范 | [FORMAT.md](FORMAT.md) | QNC2 字节布局、layoutflags、ULEB128、校验顺序/错误、ROW RUN 行级语法与 gamma |
| 设计依据 | [DESIGN.md](DESIGN.md) | 旧 32 B 审计、字段必要性、备选与信令、内存/流式语义、冻结建议与行数归属 |
| 原型 | [qnc2.hpp](qnc2.hpp) | 独立 C++17：QNC2 头/尾/CRC/ULEB、YUVA10 flags7 基线编解码、ROW RUN 编解码、增量流式与一次性解码 |
| 自测 | [qnc2_test.cpp](qnc2_test.cpp) | 5931 项检查（矩阵/极值/负向/流式/单遍计数/补零/CRC） |
| 45 项对照 | [qnc2_compare.cpp](qnc2_compare.cpp) | 读既有 45 项 raw；同 proto 编两种模式；对照 QOY4、QNA9 v2 实际流 |
| CLI | [qnc2_tool.cpp](qnc2_tool.cpp) | `encode --mode rowrun|base`、`decode --stream ... [--chunk N]`、`verify` |
| 实际流/导出 | [emit_streams.py](emit_streams.py) | 导出 90 条实际流与 SHA-256 清单到 ignored build |
| 独立校验 | [verify_results.py](verify_results.py) | 只用 Python 标准库重新解析容器/CRC/SHA/纯色 token/对账 CSV；不调用 C++ |
| 复跑 | [build.sh](build.sh)、[run_all.sh](run_all.sh) | WSL GCC 16.2.1、Python 3.14.10；全流程一条命令 |
| 结果 | [results/comparison.csv](results/comparison.csv) | 45 项逐项字节/回环/统计；含全部失败与回退项 |
| 摘要 | [results/summary.txt](results/summary.txt)、[results/selftest.log](results/selftest.log)、[results/independent_verify.log](results/independent_verify.log)、[results/line_counts.txt](results/line_counts.txt) | 实测小日志 |
| 忽略产物 | `bin/qoi-next-research/build-container10/` | 编译物、`streams/<set>/<id>.qnc2-{rowrun,base}` 共 90 条、`streams.tsv`、日志 |

WSL 工作树根执行：

```bash
bash research/qoi-next/container10/run_all.sh
```

依赖：既有 45 项 alpha raw（`research/qoi-next/alpha9/items_alpha9.tsv` 所列路径别名；实际读 `bin/qoi-next-research/build-alpha9/review9.tsv`）；yuva10 已产出的实际流与 `research/qoi-next/yuva10/results/comparison.csv`（用于 QOY4 与逐位对账）。未修改这些只读输入。

## 2. 纯色 256×256 实际结果

两个样本均为 256×256 YUVA420P，四平面各自全常值；常值由独立 Python 从 raw 核对：

| 匿名样本 | 常值 Y/U/V/A | QOY4（既有对照） | QNA9 v2 实际 | QNC2 无跨行（0x05） | QNC2 ROWRUN（0x0D） | 判定 |
|---|---:|---:|---:|---:|---:|---|
| syn_flat_transparent | 47 / 132 / 126 / 0 | 34 B | 146 B | 127 B | **26 B** | ≤33 B，比 QOY4 小 8 B |
| syn_flat_semitransparent | 81 / 149 / 111 / 128 | 34 B | 150 B | 131 B | **26 B** | ≤33 B，比 QOY4 小 8 B |

26 B 的逐段对账（两样本相同）：头 9 B（`QNC2`4 + `0D`1 + width `80 02`2 + height `80 02`2）+ 载荷 13 B（104 bit）+ 尾 4 B CRC；pad 0 bit。载荷 = Y/A 各 `2+8+gamma(256)=27` bit + U/V 各 `2+8+gamma(128)=25` bit = 104 bit；解码后 768 个行全部由四个 CONST_RUN token 覆盖（const_rows=768，coded_rows=0）。实际流（ignored build/streams/legacy15/）：

```
syn_flat_transparent.qnc2-rowrun      (26 B)
514E43320D80028002BF0004981010B01F2060008000C824F760
syn_flat_semitransparent.qnc2-rowrun  (26 B)
514E43320D80028002470104B81210F01B2060408000A0736475
```

这两个纯色样本不是 ROW RUN 的特码：原型另外对 5 组任意常值（含全 0、全 255、任意四值等）编码同样为 26 B 并逐字节回环（selftest 输出）。CONST_RUN 只带任意 8-bit 值，不识别“两种颜色”。

## 3. 45 项透明回归集实际对照

45 项均为既有回归集（legacy15 + round8_alpha 3 + round9_holdout 27），未新增/冒充留出。全量逐项见 [results/comparison.csv](results/comparison.csv)。

| 汇总，45 项 | 总字节 | 对 QOY4 胜/平/负 | 备注 |
|---|---:|---:|---|
| QOY4 既有实际 | 19,733,097 | — | 上游四通道对照 |
| QNA9 v2 实际（yuva10，32 B 容器） | 14,344,293 | 34 / 0 / 11 | 45/45 等于 review 估算 |
| QNC2 基线（0x05，无 ROW RUN） | 14,343,413 | 35 / 0 / 10 | 比 QNA9 v2 少 880 B（头尾 32→13 B 等） |
| **QNC2 ROWRUN（0x0D）** | **14,340,714** | **38 / 0 / 7** | 比基线少 2,699 B；比 QNA9 v2 少 3,579 B |

对账：

- 基线载荷 vs yuva10 实际流：45/45 去头尾后逐位相同，`payload_bits` 也相同；two modes 45/45 回环逐字节等于 raw。
- ROWRUN − 基线 = −2,699 B（−0.01882%），其中两个纯色样本贡献 −101、−105 B；其余 43 项合计 −2,493 B（36 小 / 4 平 / 3 大，最大增幅 +2 B）。按子集：legacy15 −885 B（15 项）、round8_alpha −62 B（3 项）、round9_holdout −1,752 B（27 项）。
- ROWRUN − QNA9 v2 = −3,579 B（−0.02495%）；ROW RUN − QOY4 = −5,392,383 B。
- 相对无 ROW RUN 基线变差的只有：`r8game09` +2 B、`r8game11` +2 B、`real_icon_ignore` +2 B；持平 4 项：`r9a03`、`real_icon_answer`、`real_icon_ribbon`、`syn_alpha_ramp`；其余 38 项变小。节省最多：`r9a23` −321、`r9a24` −313、`real_icon_splash` −294、`r9a25` −186、`r9a26` −156、`r9a21` −153、`r9a20` −126、`real_icon_icecream` −110 B。
- ROW RUN 相对 QOY4 仍失败的 7 项（全部保留在 CSV）：`real_icon_answer` +156 B、`real_icon_ignore` +717 B、`real_icon_ribbon` +3,545 B、`real_icon_family` +6,282 B、`syn_icon_antialiased` +5,862 B、`r9a05` +8 B、`r9a13` +488 B。ROW RUN 把基线的 10 个失败减少到 7 个：两个纯色样本与 `r9a09` 从负转胜。

### 3.1 普通非纯色流上的信令影响（只报字节）

理论开销见 DESIGN §3.4：普通行（y>0、非重复）仍是 1 bit，与旧 flags7 的 COPY 位相同；每平面首行多 1 bit（整帧 +4 bit）；短的孤立重复行段会多花 bits（n=1 为 1→3 bit）。45 项实测：仅 3 项各 +2 B（都是少量孤立/短重复行），4 项持平，38 项净减少；非纯色 43 项合计 −2,493 B。没有出现“每个普通行多 2 bit 导致多数图变差”的情况。

## 4. 正确性、单遍与负向验证

`qnc2_test`：**checks=5931 failures=0**（[results/selftest.log](results/selftest.log)）。覆盖：

1. **往返矩阵**：20 组宽高（1×1、1×7、2×2、3×5、7×3、15×1、16×16、17×5、31×9、32×32、33×17、47×29、64×33、96×96、127×65、128×128、129×15、255×17、256×256、284×284）×12 种内容（常量/渐变/行重复/稀疏透明/噪声/单像素异值/单列等）×两种模式 = 480 次实际编码→解码逐字节比较；检查每平面/行覆盖与统计。
2. **纯色/边界**：5 组任意常值 256×256 的 0x0D 流均为 26 B、104 bit、4 个 CONST_RUN、768 行；同时编/解基线；边界 W=1,H=65536 常量流实际 34 B（168 bit，gamma(65536)），W=65536,H=1 为 19 B（44 bit，三字节 ULEB128），均回环。
3. **单遍读取审计**：矩阵每次编码后检查 `RowSource.read` 调用次数 = `2H+2ch`、读取总字节 = raw 大小且只前进一次；常量判定/上一行比较只读行缓冲。行级待定状态只保存 kind/value/count。原型输出向量只追加，头先写、尾后写。
4. **负向**：null、<4 B 截断、旧 magic→ERR_LEGACY、未知 magic→ERR_MAGIC、14 个非法 flags→ERR_FLAGS、合法未实现 profile（0x00/0x04/0x01）→ERR_UNSUPPORTED、ULEB 非最短→ERR_GRAMMAR、0 维→ERR_DIMENSIONS、>65,536/4 字节 varint/raw 超限→ERR_LIMIT、容量不足→ERR_CAPACITY、尾随→ERR_TRAILING、CRC 损坏→ERR_CRC、补零非零→ERR_PADDING；所有严格前缀（<长度）与所有单 bit 翻转（小流 8×字节数）均非 OK。
5. **ROW RUN 定向负向**：REPEAT_RUN 在 y=0→ERR_PREFIX；CONST_RUN n>剩余行→ERR_RUN；gamma k>16→ERR_RUN；RUN count 超完整块→ERR_RUN；UP body tag15→ERR_GRAMMAR；首行 UP→ERR_PREFIX；tag14 转义后 u<4→ERR_GRAMMAR；Rice 一元过 long→ERR_BITS。
6. **流式**：6 条代表流（纯色/小基线/小 ROWRUN/中图/稀疏/渐变）×10 种分片 {1,2,3,5,8,13,64,257,1024,100000}，`feed` 全部接受为 NEED_MORE，`committed` 在 `finish()` 返回 OK 前一直 false，`finish` 后 raw 逐字节相等；空 feed 交错通过；末字节 CRC 损坏时 feed 或 finish 返回 ERR_CRC 且 committed=false；多一字节→ERR_TRAILING；截断 1..40 B（或全长）全部非 OK 且未提交；头前 5 B 非法 flags/旧 magic 尽早拒绝。
7. **增量缓冲**：256×256 噪声流的 0x0D 流 108,188 B，以 64 B 分片流式解，`maxBufferedBytes=64`（仅该配置实测；不声明固定上限）。

**独立 Python 校验**（[verify_results.py](verify_results.py)，结果 [results/independent_verify.log](results/independent_verify.log)）：不调用 C++，只用标准库重新解析 90 条实际流的 magic/flags/ULEB/尺寸/CRC32/末字节补零/长度、SHA-256、CSV 对账；核对 45 项基线载荷与 yuva10 实际载荷逐字节相同；对两个纯色 0x0D 流逐位解 4 个 CONST_RUN token（含 gamma）并验证解码常值与 raw 每字节一致。结果 `PASS checks=2342 items=45 streams=90`。

## 5. 行数归属（原型实测，非 C99 正式计数）

`python3 research/qoi-next/container10/count_lines.py`（去空行与 // 注释；输出见 [results/line_counts.txt](results/line_counts.txt)）：`qnc2.hpp` 原始 835 行、非空非注释 794 行。

| 归属 | 行数 | 说明 |
|---|---:|---|
| 容器核心 status/flags/CRC/raw/ULEB/parseHeader/appendUleb | 121 | 必要，应计入核心 |
| 编码器 QNC2 头尾胶水 | 23 | 必要，应计入核心 |
| 流式框架/一次性入口（StreamDecoder，不含 decodeUnit 行级分派） | 219 | 必要流式/校验/暂存/回收代码，应计入核心；C++ 写法较冗长，C99 需实测 |
| **容器必要合计（含流式框架）** | **363** | 不能当免费适配器 |
| ROW RUN：gamma 读写 27 + 行包络/编码循环 101 | **128** | 若正式核心纳入 0x0D 则计入；循环含基线兼容分支/统计，精简会少些 |
| 共享 YUVA10 块体/GH/位读写 288 | 288 | 不属于容器新增；由 c99ref10 核心已有预算 |
| 其它常量/辅助未归类 | 15 | — |

本原型只供格式验证，不直接作为 C99 代码；正式行数由 c99ref10 实测。C++17 写法的 363 行容器提醒：800 行总预算下若照搬会紧张，必须用更紧凑的 C99 写法或重新确认预算，但不能把容器读写/校验从核心预算中移除。

## 6. 结论、冻结建议与集成注意

1. **冻结 QNC2 包络 v1**：4 B `QNC2` magic、1 B layoutflags、最短 ULEB128 w/h、尾仅 4 B 全流 CRC32；无 payload_bits/头 CRC/raw_size。256×256 固定开销 13 B（旧 32 B）；保留旧 QNC1 及其它格式不动。
2. **纳入 `layoutflags=0x0D` 的 YUVA420P ROW RUN 作为正式核心候选**（lead 已同意按证据纳入）：通用行首三态前缀 + Elias gamma 计数；纯色 26 B 过门，45 项净省 2,699 B 且普通流仅 3 项各 +2 B。若不纳入它，纯色 ≤33 B 无法成立。`0x05` 基线 profile 保留，用于对照/兼容；不在帧内逐图试选。
3. **最小正式接口**（c99ref10 已收）：`qnc2_parse_header` 返回 header_bytes/raw_bytes；一次性 `qnc2_decode` 仅全部校验（含 CRC）通过才 OK；流式 `qnc2_decoder_init/feed/finish`，`finish()==OK && COMPLETE` 才置 committed；未实现但合法的 profile 返回 `ERR_UNSUPPORTED`，未知 flags→`ERR_FLAGS`，旧 magic→`ERR_LEGACY`。完整校验顺序与错误码见 FORMAT §5，精确位级语法见 FORMAT §6。
4. **未做/留给集成**：QNC2 与正式 C99 核心尚未集成；原型不实现 RGBA10/RGB8/I420/非 YUVA payload。`0x04` 仅按 rgba10 冻结 FORMAT 约定绑定，尚未在 QNC2 下实编实解（rgba10 自身实际流已有 30,727,781 B 对照，但那是其 32 B 容器结果）。verify10 独立复核 90 条流与 qnc2_test 尚待其反馈。
5. **不做进一步扩张**：不为纯色再加专用码，不改旧流，不需扩容器版本；本轮停止在可解决纯色目标的最小设计。性能/SIMD/CUDA 留给后续轮次且本轮不给结论；原型内存结构不是固定内存承诺。

## 7. 失败样本保留

- 对 QOY4 仍失败的 7 项完整保留在 [results/comparison.csv](results/comparison.csv)，对应实际流在 ignored `build-container10/streams/`，未删除或重采样。
- 相对 QNC2 无 ROW RUN 基线退化的 3 项（各 +2 B）与持平/变小项全部逐项列出，不隐藏短 run 信令代价。
- 负向输入/期望错误在 [qnc2_test.cpp](qnc2_test.cpp) 固化，失败若出现会输出并返回非零；本次 0 failure；流式 CRC 失败测试及严格截断测试保留在自测中。
