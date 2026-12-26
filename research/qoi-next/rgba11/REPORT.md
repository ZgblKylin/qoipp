# RGBA11 报告：QNC2 RGBA 第二颜色表 64/256/1024 槽实际码流

任务：tree-63731d7c648bbd7a / rgba11 / task-56。分支 `feat-qoi-next`，用户已提交基线 `17a3a38`。工作范围只有 `research/qoi-next/rgba11/` 与 ignored `bin/qoi-next-research/build-rgba11/`；旧目录只读引用。

**数据集口径：旧 45 项与第十轮新 74 项都是此前已用于候选选择的设计集，不是新留出。** 本轮三个配置各自固定、不逐图选择。本报告严格区分：**实际字节**来自实际生成、逐条回环并校验过的完整 QNC2 流；**估算**来自 ignored `rate.csv` 的码长公式列（实际流生成前只有估算）。本轮目标是实际结果等于既定目标；若不等本报告会逐项解释；本次 357 条全部相等。不包含性能/SIMD/CUDA 结论。

## 1. 结论摘要

实现并实际验证了 QNC2 RGBA32 的三个新 profile（layoutflags 固定）：

| 配置 | layoutflags | SYNTAX | b | 第二表槽数 | INDEX2 位数 | 是否正式候选 |
|---|---:|---:|---:|---:|---:|---|
| RGBA11-64 | `0x1C` | 3 | 6 | 64 | 10 | 是 |
| RGBA11-256 | `0x24` | 4 | 8 | 256 | 12 | 是 |
| RGBA11-1024 | `0x2C` | 5 | 10 | 1024 | 14 | 是 |
| RGBA10 基线 | `0x04` | 0 | 无第二表 | — | — | 历史对照/回归（旧语义不变） |

实际生成 119 项 × 3 配置 = **357 条正式完整流**（另有 119 条 0x04 基线回归流、119 条独立 no17 消融流，全部放在 ignored build 中，不计入正式 357）。所有 595 条均显式 profile 与 AUTO 双重解码逐字节回环；357 条正式流逐项实际字节与 rate.csv 的 cache64/cache256/cache1024 估算**完全相等（差 0）**，且对 rate.csv 所带上游 QOI RGBA 实际字节全部胜出。

## 2. 实际主结果（119 项 × 3 配置）

| 配置 | 实际总字节 | rate.csv 估算总字节 | 实际−估算 | 逐项估算一致 | 对 QOI 胜/平/负 | 最窄余量 |
|---|---:|---:|---:|---:|---:|---|
| b6 / 0x1C / cache64 | **39,550,717** | 39,550,717 | 0 | 119/119 | **119 / 0 / 0** | 122 B（r9a18） |
| b8 / 0x24 / cache256 | **38,428,022** | 38,428,022 | 0 | 119/119 | **119 / 0 / 0** | 122 B（r9a18） |
| b10 / 0x2C / cache1024 | **37,933,204** | 37,933,204 | 0 | 119/119 | **119 / 0 / 0** | 122 B（r9a18） |

实际值分别等于任务既定目标 39,550,717 / 38,428,022 / 37,933,204 B。最窄项 r9a18：三个配置实际均为 569 B，rate.csv qoi4=691 B，余 122 B。没有实际与目标/估算偏差需要解释。

### 2.1 分组（实际字节，均来自实际流文件）

| 配置 | 旧45（45项） | 主组61 | 补充13（new_sysui_fresh） | 全119 |
|---|---:|---:|---:|---:|
| b6 | 30,670,780 | 8,671,162 | 208,775 | 39,550,717 |
| b8 | 30,582,983 | 7,640,489 | 204,550 | 38,428,022 |
| b10 | 30,401,304 | 7,327,583 | 204,317 | 37,933,204 |

- b8 的主组 61 = new_char_expressions 6,571,232 + new_reaction_small 586,634 + new_char_card 466,799 + new_ui_logo 15,824 = 7,640,489 B；补充 13 为 204,550 B；旧 45 为 30,582,983 B，与目标逐组一致。
- 对 QOI 的分组胜出：三个配置在旧45/主组61/补充13 分别为 45/61/13 全胜（每配置每项均严格更小）。最窄仍为 r9a18 122 B。
- 完整原始分组（new_char_expressions=28、new_reaction_small=30、new_sysui_fresh=13、new_ui_logo=2、new_char_card=1、old45=45）及每项明细见 `results/summary.json`、`results/comparison.csv`。

### 2.2 相对基线与 QOI 的实际字节差（不是增幅/性能）

| 配置 | 相对 0x04 基线实际减少 | 对 QOI 实际节省 |
|---|---:|---:|
| b6 | 980,081 | 11,864,590 |
| b8 | 2,102,776 | 12,987,285 |
| b10 | 2,597,594 | 13,482,103 |

QOI 列来自 rate.csv `qoi4`（上游 QOI RGBA 实际字节，合计 51,415,307 B）。正式配置的实际总量顺序为 b10 < b8 < b6；三者对 QOI 均 119/0/0 胜。

### 2.3 实际码字使用计数（编码器实际统计；已核对解码器模式计数一致）

| 配置 | 实际 INDEX2 次数 | 实际 REF17 次数 | 实际 RGBA literal 次数 | changed pixels |
|---|---:|---:|---:|---:|
| b6 | 506,776 | 133,882 | 414,062 | 23,979,564 |
| b8 | 1,158,197 | 118,547 | 253,409 | 23,979,564 |
| b10 | 1,682,351 | 76,961 | 143,743 | 23,979,564 |

这些是实际流中写出的码字计数；REF17 未消失（b10 较少但仍有 76,961 次），第二表越大 INDEX2 替代越多。计数不含任何估算。

### 2.4 逐项对照/实际成果文件

- `results/comparison.csv`：357 行（119 项 × b6/b8/b10），列含 item、group3、group、width、height、profile、flags、b、rate_column、**actual_bytes**、**estimate_bytes**、delta_bytes、estimate_match、payload_bits、header_bytes、payload_bytes、pad_bits、stream_sha256、qoi4_bytes、verdict、margin_bytes、roundtrip_exact、roundtrip_auto_exact、modes_equal、layout_equal 及各模式/QOI 计数。实际与估算分列。
- `results/streams_sha256.csv`：595 条（正式 357 + 基线 119 + 消融 119）实际流的 profile/flags/b/字节数/SHA-256 列表。
- `results/summary.json`、`results/summary.md`：自动生成汇总（包含目标对照所需数字、分组、最窄余量、估算一致性、消融）。
- `results/raw_inputs.csv`：119 个输入 raw 的路径、字节数、SHA-256（现有 ignored 目录读取的原始像素）。
- `results/verify_actual.log`、`results/independent_verify.json`：独立 Python 校验（只用 stdlib 读实际流文件，重算 SHA/CRC/补零/ULEB/头/SHA 表/rate 与 summary 一致性），595 行结构全部通过、0 错误。

## 3. 0x04 历史基线回归（无第二表）

- 用同一个编码器固定 `PROFILE_BASELINE (0x04)` 重新生成 119 条实际 QNC2 流：实际总字节 **40,530,798 B**；rate.csv `rgba` 估算总字节 40,530,798 B；逐项一致 119/119，差 0；对 QOI 94 胜 / 0 平 / 25 负（与 review-rate10 的“当前 0x04 实际”一致）。
- 基线 0x04 实际分组：旧45 30,726,901；主组61 9,590,861；补充13 213,036 B。详见 `results/baseline_0x04.csv`。
- 小型合成流上，0x04 的载荷字节与只读旧 `rgba10` 的 QNA9 v2 载荷逐字节相同（payload_bits 相同）；旧冻结 C99 参考解码器能解 0x04 基线流并得回原 raw。
- 0x04 中 `0xE0..0xFD` 仍是非法码字（自测确认 `0xE0/0xEF` 等返回 `ERR_GRAMMAR`），不会把旧 profile 误按第二表解释。

## 4. no17 实际消融（可选对照，不混主结果）

这是**仅编码器策略**对照：仍用 `0x24` 合法载荷语法，但选择像素码字时禁用 17-bit REF17 候选（A 不同且 hint 未匹配先按 RGBA literal 40 bit），再按同样的 `t2[idx]==v && 12<旧位数` 规则用第二表。没有新增 flags/profile，不逐图选择，解码器不猜测该策略；其流不计入正式 357 条。

| 消融项（实际） | 结果 |
|---|---|
| no17 实际总字节 | **38,596,730 B**（= rate.csv cache256_no17 估算总字节；逐项一致 119/119，实际−估算 0） |
| 对 QOI 胜/平/负 | **118 / 0 / 1**；唯一负项 `real_icon_family` 实际 9,024 B vs QOI 8,937 B（+87 B） |
| 相对正式 cache256 | 实际总多 168,708 B；`real_icon_family` 多 1,053 B（9,024 vs 7,971） |
| 分组对 QOI | 旧45 44/0/1；主组61 61/0/0；补充13 13/0/0 |

可确认的互补关系（实际数字）：`real_icon_family` 上正式 b8 的 17-bit REF17 保留是有益的（去掉后由胜 966 B 变为负 87 B），而 no17 在其余大量样例更差；因此主结果保留 REF17，不把 no17 混入正式配置。逐项对照见 `results/ablation_no17_256.csv`，逐项差见 summary.json 的 `ablation_no17_256.item_deltas_vs_cache256`。

## 5. 实现与格式要点（完整 bit-exact 见 FORMAT.md）

- **QNC2 外壳沿用 container10**：`QNC2`、1 B layoutflags、最短 ULEB128 宽高、LSB-first 载荷、全流 4 B CRC-32/ISO-HDLC、末字节未用高位补零、载荷自定界。`0x1C/0x24/0x2C` 分别固定 SYNTAX 3/4/5 → b=6/8/10；flags→b 不猜测，其它组合 `ERR_FLAGS`。
- **第二表**：`t2[2^b]` 全零初始；`bucket_b(v)=((uint32_t)(v*2654435761u))>>(32-b)`，取高 b 位。旧 `color[64]`、`hint[64]`、`prev=0x000000FF`、17-bit REF17、旧 INDEX/DIFF/LUMA/RGB/RGBA、COPY_UP 49152 B 预算、RUN 与短尾规则全部保留。
- **INDEX2**：首 8-bit 数值 `0xE0|(idx&15)`（高半字节前缀 1110 + 索引低 4 位），随后 `b-4` bit 的 `idx>>4`（LSB-first），总 `4+b`=10/12/14 bit。解码读 `idx`、`v=t2[idx]` 后校验 `idx==bucket_b(v)`；未写入非 0 槽读出 0 而 `bucket_b(0)=0≠idx` → `ERR_GRAMMAR`；槽 0 的零初始化 `v=0,idx=0` 合法。已写入槽保持 `slot==bucket(t2[slot])` 不变量。旧 0x04 不解释 `0xE0..0xEF`。
- **编码器选码**：只在 `v!=prev`；先用旧次态算旧最佳码字（旧 INDEX8；A 不同且旧 hint 的 RGB 匹配 → REF17 17；否则 RGBA 40；A 相同则旧 DIFF8/LUMA16/RGB32），再在 `b>0 && t2[bucket]==完整v && 4+b<旧最佳位数`（严格短）时用 INDEX2。旧 INDEX8/DIFF8 仍胜出；旧 REF17/字面量如被更短 INDEX2 命中则替代。查表先于写入。提交顺序：`color[slot]=v; hint=slot; t2[bucket]=v; prev=v`。
- **所有模式的状态**：编码器在决定组模式前对组内每个 `v!=prev` 像素选码并提交（即使最终选 GW8/COPY_UP）；解码器在 GW8/COPY_UP 普通像素用 `note_plain`（仅 v!=prev 才写 color/t2/prev），RUN 不改状态，MASK mask=0/短尾 same=1 不改；显式旧 QOI 码字沿用 RGBA10 的“无条件写 color/prev”，附加 t2 只在 v!=旧 prev 时写；INDEX2 按校验后写 color/prev 并幂等写 t2。短尾和跨行状态、left 由组末重建像素重算，均与 FORMAT 一致。
- **模式重选**：`cost_mask=11+Σ实际码字位数`（新 INDEX2 计 4+b），与 `cost_gw=13+8*(wR+wG+wB+wA)` 重新比较；GW8 优先于 MASK 当且仅当 `cost_gw<=cost_mask`，COPY_UP（y>0 且 4W≤49152）仍优先（changes>0 时），changes==0 仍 RUN。无逐图/profile 自适应开关。
- **错误/兼容**：旧解码器（container10 C++ `qnc2::decode` 与旧冻结 C99 `qoi_next_decode`）对三个新 flags 均拒绝（`ERR_FLAGS`/`QOI_NEXT_ERR_FLAGS`）；新显式 profile 解码器对 flags 不符（含对旧 0x04）返回 `ERR_FLAGS`；AUTO 按 flags 正确解 0x04 旧语义或新 b 语法，不猜 b；旧 QNA9/QNC1 等 magic → `ERR_LEGACY`；合法非 RGBA flags（0x00/0x01/0x05/0x0D，以及本轮暂定 YUVA 0x15）由本 RGBA-only 解码器报 `ERR_UNSUPPORTED`，未知 flags → `ERR_FLAGS`。

完整规则（位布局、验证顺序、错误码、边界与实测向量）见 [FORMAT.md](FORMAT.md)。实现：[qn_rgba11.hpp](qn_rgba11.hpp)、[rgba11_tool.cpp](rgba11_tool.cpp)。

## 6. 自测与独立校验

### 6.1 C++ 自测（`results/test.log`，42,999 checks / 0 failures，PASS）

覆盖：
- 常量与哈希（flags→b 固定、SYNTAX 映射、bucket 高 b 位与嵌套关系、v=0→0、乘法 mod2^32 独立 64-bit 对照）；
- **两表冲突**（旧 INDEX8 与 t2 同时命中旧 INDEX 胜；DIFF8 命中仍胜；LUMA16/RGB32/RGBA40/REF17 命中被更短 INDEX2 替代；hint 旧快照、`allow_ref17=false` 不产生 REF17）；同 RGB 不同 A 不算完整命中；透明隐藏 RGB 保持、256 个 alpha 值、透明/半透明像素回环；
- **所有模式状态更新**：GW8 组内首现→之后 INDEX2（解码器必须从 GW8 写表）；旧 INDEX 码字恢复 t2 后下一像素 INDEX2；COPY_UP 行复制后恢复 t2 再 INDEX2；短尾首现→下一行 INDEX2；REF17 写表→INDEX2；全 prev 图 RUN 后编码器 t2 全零不变；
- **全表**：b=6/8/10 分别写满 64/256/1024 个不同槽，检查编码器最终 t2 每个 slot 非零且 `bucket(t2[slot])==slot`，第二行旋转重排后出现 INDEX2 且回环；
- **短尾/跨行**：w=1..100 多宽度、h=1..3、随机/小调色板/重复行矩阵，所有 profiles 与基线；显式 profile 与 AUTO 解码均逐字节相等、模式统计相等、payload 位算术/头长/补零/CRC/上界一致、重复编码确定性；
- **COPY_UP 门限**：W=12288（4W=49152）两行相同→copy_up_groups=12288/8=1536；W=12289（49156）→0；并构造 W=12289,H=2 的全 prev 流把第二行首组前缀改成 111 → 解码 `ERR_PREFIX`；首行 COPY_UP → `ERR_PREFIX`；RUN 越行 → `ERR_RUN`；
- **非法未命中/保留码**：三个新 profile 的 idx=1 与 idx=2^b-1 未写槽 READ0 → `ERR_GRAMMAR`；idx=0/v=0 构造合法命中接受；新 profile 的 0xF0/0xFD → `ERR_GRAMMAR`；旧 0x04 的 0xE0/0xEF/0xF0/0xFD → `ERR_GRAMMAR`；
- **格式/版本/完整性**：对合法小流所有严格前缀（every cut）→ `ERR_TRUNCATED`；尾随插入字节→`ERR_TRAILING`；末字节高位非零（重算 CRC）→`ERR_PADDING`；CRC 破坏→`ERR_CRC`；容量查询→`ERR_CAPACITY`；256 个 flags 值全分类（已知 RGBA/已知非RGBA/非法）；旧 magic 7 种 → `ERR_LEGACY`、QNC3→`ERR_MAGIC`、空/短参数；ULEB 非最短→`ERR_GRAMMAR`、0 维→`ERR_DIMENSIONS`、65537/第4字节→`ERR_LIMIT`、65536×16384 raw=2^32→`ERR_LIMIT`、截断 ULEB→`ERR_TRUNCATED`；
- **兼容边界/旧参考**：旧 container10 C++ 与旧 c99ref10 C99 解码器拒绝 0x1C/0x24/0x2C 新 flags；显式新 profile 解码器拒绝旧 0x04 与其他 b 的 flags；AUTO 能解 0x04 旧语法；0x04 基线流在与旧 QNA9 v2 载荷逐字节比对中一致；旧 C99 参考成功解 0x04 回原 raw。

### 6.2 实际流/独立校验

- 批量工具对每一项、每个 profile 读一次 raw，编码出完整 QNC2 文件、写 ignored 流文件、同时做显式 profile 与 AUTO 两次解码并比较 raw；595 条记录（357 正式 + 119 基线 + 119 消融）`roundtrip_exact=595/595`、`roundtrip_auto_exact=595/595`、`modes_equal=595/595`、`layout_equal=595/595`。
- 独立 Python `verify_actual.py` 只读实际流文件重算：存在/长度、SHA-256、QNC2 magic/flags、最短 ULEB 宽高、头长、CRC32、末字节补零、payload_bits/pad 算术、rate.csv 的逐项列一致、verdict/margin 推导、595 条 SHA 列表一致、raw 输入清单、summary 与目标分组一致。结果：`ok=true, error_count=0, rows=595, struct_ok=595`（见 `results/verify_actual.log`）。
- 文件清单 SHA：`results/artifact_sha256.txt`（源文件、文档、脚本、结果与小工具/测试二进制）；实际流 SHA 见 `results/streams_sha256.csv`。

## 7. 复现

环境：WSL2 Linux（x86_64），GCC 16.2.1 `g++ -std=c++17 -O2`，Python 3（stdlib）；raw 使用既有 ignored `build-alpha9/...` 与 `build-round10-newdata/raw/<id>/rgba32.raw`。

在 WSL 中从任意目录：
```bash
bash research/qoi-next/rgba11/run_all.sh
```
依次重建工具/测试（`build.sh`，输出只写 ignored `bin/qoi-next-research/build-rgba11/`）、跑自测、跑 119 项批量编码/回环/汇总（`summarize_rgba11.py`）、独立文件校验（`verify_actual.py`）、SHA 清单（`sha_manifest.py`）。单独步骤：`rgba11_tool batch|encode|decode|--help` 见 `rgba11_tool.cpp`；`results/test.log` 是完整自测日志。

主要实际文件（ignored）：`bin/qoi-next-research/build-rgba11/streams/b6/<id>.qnc2`、`streams/b8/<id>.qnc2`、`streams/b10/<id>.qnc2`（357 条）；另有 `streams/base/<id>.qnc2`（0x04 回归）与 `streams/ablation_no17_b8/<id>.qnc2`（消融）；`build-rgba11/logs/batch.jsonl` 是批量实际记录。

## 8. 范围与限制

- 只用旧 45 + 第十轮 74 两个设计集；没有新留出集；不把这些结果说成泛化/新留出。
- 不报告性能/SIMD/CUDA，不推断吞吐；第二表 256/1024/4096 B 只是算法状态占用，不是性能测量。
- QNC2 外壳保持稳定；只新增 RGBA 的三种 flags，未改 YUVA/I420/RGB profiles；`0x15` 仅作为已知非 RGBA flags 返回 `ERR_UNSUPPORTED`，不实现其语法。
- 编码器/解码器是标量参考实现；输入与输出缓冲由调用方提供。旧目录未改；没有执行 git add/commit/stage。C99 正式集成（c99ref11）与实际流对拍由 c99ref11 负责，本目录提供流和 SHA。
