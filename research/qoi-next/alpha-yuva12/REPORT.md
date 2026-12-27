# QOI Next 第十二轮：14 个 YUVA 失败项逐块/平面成本分析（alpha-yuva12）

- 任务：共享 `task-66`；Timeline tree=`tree-12baf26830d48f66`，tasks=`alpha-yuva12`；负责人 `alpha-yuva12`。分支 `feat-qoi-next`，工作目录为仓库 worktree。
- 写入范围：仅 `research/qoi-next/alpha-yuva12/` 与 ignored `bin/qoi-next-research/build-alpha-yuva12/`。旧 raw、第十一轮 raw、`research/qoi-next/{yuva11,round11-verify,round11-newdata,...}` 只读；未修改其他 agent scope，未 `git add/commit/stage`。
- **范围与边界**：纯分析，不新增语法，不实现 `packed`/`hybrid`；SIMD/CUDA/性能结论不涉及。旧 119 + round11 新 25 都是设计集；这里是对已观察到的 14 个失败项做事后诊断，不是新留出或总体代表。原计划目前只覆盖四平面 YUVA420P 的现有 0x15；**4:4:4 / 4:2:2 未实现、未评估**。
- **实际与估算分开**：本报告所有字节/位数/块数均来自实际完整码流、上游实际编码或原 raw 的确定性几何统计；没有使用估算列（`all_packed`/`all_hybrid`/`A_packed` 等未使用），也没有估算任何新语法的潜在节省。表中“主因类别”是对实际加和项的比较归类，不是估算字节。

## 0. 结论先行

1. **14/14 可复现实际流**：用只读 `yuva11_tool.cpp` + `qn_yuva11.hpp`（编译产物 SHA256 与 round11-newdata 冻结值 `f47b8fb8…c28983f` 相同）重编 14 条 0x15 实际流，字节数、`stream_sha256` 与 tracked 实际结果**全等**，decode 回环 raw **全等**。QOY4/QOY3 用未改 `third_party/qoy.h` 实际编码；旧 13 的 QOY4/QOY3/alpha chunk 与 `round11-verify/oracle11_recomputed.csv` 的 `qoy4/qoy3/qoyAbytes` 全等，r11a12 的 QOY4=11026 与 tracked 全等、QOY3 实际=10584。
2. **r11a12 不是“整条流被 A 主导”**：实际候选 11496 B；payload 91858 bits 中 YUV 85084 bits（10635.5 B，92.63%）、A 6774 bits（846.75 B，7.37%）。但相对 QOY4 的 **+470 B 失败增量**，按实际项精确加和：**A 平面 − (QOY4−QOY3) = +404.75 B（净 Δ 的 86.1%）**，YUV − QOY3 非固定部分 = +73.5 B，头尾固定开销 −9 B，补零 +0.75 B；四项合计正好 **+470.0 B**。QOY4−QOY3=442 B，且实测 QOY4 alpha chunk=442 B（joint=0），所以这里 A 平面对比的是 QOY 实际 A 成本，而不是被联合游程放大的边际。
3. **二值 A 不是充分证据**：144 个设计项中 `alpha_unique≤2` 的共 10 项，9 胜 1 负（旧119 6/6 胜；新25 4 项 3 胜 1 负，唯一负项就是 r11a12）；即使严格恰好 2 个值也是 8 项 7 胜 1 负。r11a12 的 A 平面实际用了 **0 个 gap8 块**，成本来自 legacy GH/zero-RUN/整行 REPEAT_RUN；仅凭“只有两种 alpha 值”不能断言需要新增专用码，本轮不建议新增。
4. **14 项主因不是单一机制**：旧45大图以 YUV（颜色平面）为主（ribbon 为 A+YUV 双高），旧45小图/轮十小图/新小图多呈 A 相对 QOY 边际超额；轮十小图里也有 3 项 YUV 项更大。`r10u07` 是 A 占 payload 99.82% 的稀疏极端项，其 QOY4−QOY3=5894 B 中 **2242 B 是 alpha 打断颜色 RUN 的联合变化**，不能当作纯 A 成本；这正说明单看 QOY 边际会误判。
5. **gap8 与旧模式均真实使用**：14 项合计 11,553 个 gap8 块；同时有 26,534 个 legacy LEFT 块、11,237 个 legacy UP 块、3,893 个 zero-RUN token（覆盖 59,735 个完整零块，另有 tag0 余数零块）。r11a12 的 299 个 gap8 块全部在 Y/U/V，A 为 0。

## 1. 证据链与口径

### 1.1 只读工具与产物

- 候选：从只读源码编译 `yuva11_tool` 到自身 ignored build；工具 SHA256 = `f47b8fb8c32e0245ebaaf424802d952abef60a8613e13daa0c8579e15c28983f`，与 round11-newdata `tool_freeze.json` 的冻结工具 SHA 相同。源码头 `qn_yuva11.hpp` SHA256 = `99fcf5bb…dd8219d`，与冻结记录一致。
- QOY：从只读 `round11-verify/qoy_actual.c` 编译 `qoy_actual`，包含未改 `third_party/qoy.h`（SHA256 = `be5bd3225fc4670ed5f3436895cc3793b718024932bfd84fd8f3b8b6e1ebdb53`）；对原 `yuva420p.raw` 组块，分别以 channels=4 / channels=3、`QOY_FORMAT_YCBCR420A` 实际编码。
- 输入 raw：旧 45/轮十项来自只读 ignored raw；r11a12 四布局 raw 由 newdata11 恢复到 `bin/qoi-next-research/build-round11-newdata/raw/r11a12/`，大小/SHA 与 tracked `r11_items.csv` 核对一致。

### 1.2 候选实际流重生成与对账（`results/reencode_check.csv`）

- 14/14 条 `yuva11_tool encode --mode gap8` 的字节数、stream SHA256 与 tracked 实际结果全等：旧 13 对 `research/qoi-next/yuva11/results/comparison.csv`，r11a12 对 `research/qoi-next/round11-newdata/results/r11_candidates_actual.csv`。
- 14/14 `yuva11_tool decode` 回写 raw 与输入 raw SHA256 相等。
- 故后文对生成到自身 ignored `streams/*.qnc2` 的解析，等价于解析第十一轮/tracked 记录的**实际流**；流文件只在 ignored build，不放 tracked。

### 1.3 候选逐位账本（`analyze_streams.py`）

- 独立按 `yuva11/FORMAT.md` 解码完整 0x15 流：校验 header/ULEB、位流、长度、末字节高位补零、CRC、四平面回环 raw。14/14 通过。
- 每平面把全部 payload bits 归入互斥类别：行包络（CODED_ROW 前缀、REPEAT_RUN、CONST_RUN）、旧 LEFT GH、旧 UP GH、zero-RUN token、gap8（10-bit 头 + gamma + 8-bit 非零值）。逐平面验证：`bits = 行包络 + legacy LEFT + legacy UP + zero-RUN + gap8`，且所有平面 bits 之和 = payload bits。
- 与工具自报 stats 核对：coded/const/repeat rows、const/repeat runs、full/tail 块覆盖、gap8 块 full/tail/left/up/nonzero、legacy UP 块、const/zero-RUN 均相等。工具 `zero_run_blocks` 计的是“全部零残差完整块”，解析器验证其等于 **RUN token 覆盖块数 + tag0 余数完整块数**（flush 时 1–3 个零块写 4-bit tag0，不写 RUN token）。
- **位数为准**：各平面 bits 是实际流中该平面消耗的精确位数；`bits/8` 只是信息量换算，流只在整帧末字节对齐，不能把某平面的 bits/8 当作独立可存文件字节数。候选用 `*_bytes_div8` 列给出精确小数。

### 1.4 候选各平面/块账本文件

- `results/plane_accounting.csv`：14 项 × 4 平面 = 56 行，全部字段（bits、行包络、gap8 头/body/gamma/value、legacy、zero-RUN、短尾、tag0 等）。
- `results/stream_totals.csv`：每项聚合账本；`results/stream_accounting_check.json`：校验结果；`results/reencode_check.csv`：实际流一致性与工具 stats。

### 1.5 QOY4/QOY3 实际编码与 chunk 桶（`qoy_chunks.py`）

- QOY 流结构：14 B header + chunks + 8 B EOF(0xFF×8)。实际流逐 chunk 解析：alpha chunk（A18/A42/A44/A48）、颜色 chunk（321/433/554/666/865/888）、RUN chunk（RUN_1/RUN_X）。14 项 QOY4/QOY3 全部恰好消耗至 EOF，且 `chunks = alpha + colour + run`。
- **QOY4−QOY3 的口径**：QOY3 是 channels=3（无 A）的实际编码，QOY4 是 channels=4 的实际编码。两者 header+EOF 均为 22 B，边际只来自 chunks：
  `QOY4−QOY3 = QOY_alpha_chunk_bytes + [(colour4+run4) − (colour3+run3)]`。
  后一项记为 `joint`/`non_alpha_joint_delta_bytes`：alpha 改变导致颜色 chunk 选择/RUN 被打断或重启等联合变化，**不是纯 A**。当 joint=0 时，边际才等于 QOY 实际 alpha chunk 字节。
- 旧 13 的 `qoy4`、`qoy3`、`qoyAbytes`（alpha chunk 字节）与 `round11-verify/oracle11_recomputed.csv` 逐项相等；`qoyAbytes` 也正是我们解析出的 QOY4 alpha chunk 字节，互相独立校验。r11a12 的 QOY3=10584 是本轮用未改 `qoy.h` 新测的实际值（tracked round11 只给出 QOY4=11026），无冲突。
- `results/qoy_chunk_breakdown.csv`、`results/qoy_chunk_counts.json` 给出每项三类 chunk 字节、类型计数、RUN 覆盖块数与 joint。

### 1.6 Δ 的精确加和恒等式

记候选 `headerC` 为其 QNC2 头字节（7 或 9），`pad bits` 为末字节补零位数。则对每一项：

```
Δ = 候选实际 bytes − QOY4_bytes
  = [YUV_bits/8 − (QOY3_bytes − 22)]            # 候选 YUV 对 QOY3 非固定 chunk 字节
  + [A_bits/8 − (QOY4_bytes − QOY3_bytes)]      # 候选 A 对 QOY4−QOY3 边际（含 joint 的口径提醒）
  + [(headerC + 4) − (14 + 8)]                  # 候选头+CRC尾 vs QOY 头+EOF；旧/小图 header7→−11，其他 header9→−9
  + pad_bits/8                                  # 候选末字节补零，0..0.875 B
```

- 14/14 项该恒等式与 tracked 实际 Δ 完全一致（误差 0，`results/failures14_breakdown.csv` 的 `delta_reconstruction_error` 全 0）。
- 同时给出 `A − QOY_alpha_chunk_bytes` 列：当 joint>0 时它和 `A−marginal` 不同；两列并排就是为了避免把联合游程变化当纯 A 成本。
- 候选固定开销（header+4B CRC，7/9+4=11/13 B）比 QOY 固定 22 B 小，是稳定的小额优势（−11 或 −9 B）；补零是正的小额；两者已单列，不混入 A/YUV。

## 2. r11a12 深挖（152×180，K_RGBA=255，K_RGB=255，c256，open_source_app_graphics）

### 2.1 原始 alpha 几何（直接来自 raw）

- alpha 只有两个值：**0 出现 12894，255 出现 14466**；透明 47.1272%、不透明 52.8728%、partial=0。
- 相邻 alpha 变化：水平 360 次、垂直 298 次（合计 658）；至少有一个 4 邻域不同值的边界像素 982 个（3.5892%）。
- 行结构：全 0 行 8、全 255 行 0、0/255 混合行 172；与上一行完全相同的行 75（180 行中）。
- 16×16 完整块总数 1620：全 0 565、全 255 720、**混合 335**；宽 8 的短尾块 180 个：全 0 170、全 255 0、混合 10。
- 2×2 色度块总数 6840：全 0 3142、全 255 3535、跨 alpha 边界（同时含 0 与 255）**163**（2.38%）。U 有 99 个不同值（33..131），V 有 42 个不同值（126..167）。
- 解释：这是二值 alpha，但不是“只有少量边界、其余大片平坦”的简单图形：边界像素 982、混合 16×16 满块 335/1620（20.68%）、短尾混合 10/180；同时有 69 行由 REPEAT_RUN 整行复制，8 行全零走 CONST_RUN，所以 A 仍能利用垂直重复。

### 2.2 候选 0x15 四平面真实 bits / 块账本

| 平面 | bits | bits/8 (信息量 B) | 占 payload | 行 CODED/REPEAT_RUN/CONST | 行包络 bits | gap8 块 | gap8 bits | legacy LEFT 块 | legacy UP 块 | zero-RUN token/块 | zero-RUN bits |
|---|---:|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
| Y | 62403 | 7800.375 | 67.9342% | 170 / 2 / 8 | 205 | 248 | 16659 | 953 | 499 | 0 / 0 | 0 |
| U | 12127 | 1515.875 | 13.2019% | 83 / 0 / 7 | 122 | 30 | 1570 | 246 | 139 | 0 / 0 | 0 |
| V | 10554 | 1319.250 | 11.4895% | 83 / 0 / 7 | 122 | 21 | 981 | 264 | 130 | 0 / 0 | 0 |
| A | 6774 | 846.750 | 7.3744% | 103 / 69 / 8 | 267 | **0** | 0 | 564 | 61 | 70 / 405 | 910 |
| 合计 | 91858 | 11482.250 | 100% | 439 / 71 / 30 | 716 | 299 | 19210 | 2027 | 829 | 70 / 405 | 910 |

- 行数合计：coded 439 + REPEAT_RUN rows 71 + CONST_RUN rows 30 = 540 = 180+90+90+180 四平面所有行。REPEAT_RUN 令牌 35 次（A 34 次、Y 1 次），CONST_RUN 令牌 10 次（Y2、U3、V3、A2），均与工具 stats 对齐。
- 行包络之外，Y 最大头是 legacy LEFT 24571 bits（其中 953 块 = 394 非零 + 559 个 tag0 零块）与 legacy UP 20968 bits；Y gap8 16659 bits。U/V 也以 legacy 为主（LEFT+UP 分别 10435/9451 bits）。
- **A 平面没有 gap8 块**：6774 = 行包络 267 + legacy LEFT 5048 + legacy UP 549 + zero-RUN 910。A 的 927 个 coded full 块中：零残差块 710（RUN token 覆盖 405 + tag0 余数 305），非零 legacy LEFT 157 full、legacy UP 60 full；103 个 coded short-tail（102 legacy LEFT + 1 legacy UP）。
- **短尾**：全流短尾块 439 个（Y170/U83/V83/A103），其中 gap8 短尾 20 个；短尾 bits 已包含在平面 bits 内，未单独字节对齐。
- **头尾/补齐**：候选头 9 B（magic+flags 5 B + width ULEB 2 + height ULEB 2），payload 91858 bits → 11483 B（补零 6 bits=0.75 B），CRC 尾 4 B；总 9+11483+4=11496 B。

### 2.3 QOY4/QOY3 实际流与 alpha chunk

- QOY4=11026 B，QOY3=10584 B，**QOY4−QOY3=442 B**；QOY4/QOY3 的 header+EOF 均为 22 B，chunk 分别为 11004 / 10562 B。
- QOY4 的 chunk：alpha **442 B**（A18×58 =116 B，A42×163 =326 B；A44/A48 0），colour 9969 B（2805 个 chunk），RUN 593 B（338 个 RUN chunk，覆盖 4035 块）。QOY3：colour 9969 B、RUN 593 B（2805 / 338 chunks，4035 块），与 QOY4 **逐类相等**。故 joint = 0，**marginal 442 = 实际 alpha chunk 442**。
- 为什么二值 alpha 在 QOY 里便宜：改变时 A18 是 2 B；块内非全同的二值 0/255 相邻差（按有符号字节环绕）为 ±1，落在 A42 的 2-bit 差 −2..1 内，也是 2 B；全同且等于上块 a[2] 时不写 alpha chunk。221 个 alpha chunk ×2 B=442 B。候选 A 平面 846.75 B 约为它的 1.92 倍。
- 注意这不是“二值 alpha 应该用 QOY 的 A42”这种语法建议；只是解释 QOY 的 A 成本为何低。候选 0x15 的 A gap8 块为 0，说明其残差形态也没有被 gap8 选中；这与二值取值个数本身是两件事。

### 2.4 +470 B 的精确来源

| 项 | 字节 | 说明 |
|---|---:|---|
| 候选实际 | 11496 | 9 header + 11483 payload + 4 CRC |
| QOY4 实际 | 11026 | 14 header + 11004 chunks + 8 EOF |
| **Δ** | **+470** | 候选 − QOY4 |
| 候选 YUV − QOY3 非固定部分 | **+73.500** | 85084 bits/8 − (10584−22) = 10635.5 − 10562 |
| 候选 A − (QOY4−QOY3) | **+404.750** | 6774/8 − 442 = 846.75 − 442 |
| 候选 A − QOY alpha chunk | +404.750 | joint=0，故与上一行相等 |
| 头尾固定差 | −9.000 | 候选 9+4=13 vs QOY 14+8=22 |
| 补零 | +0.750 | 6 bits |
| 重算合计 | **+470.000** | +73.5+404.75−9+0.75=470.0，与 Δ 相等 |

- **增量主因是 A 平面相对 QOY 的高 404.75 B**：占净 Δ 的 86.1%；若只看 payload 对位（不扣固定头尾），payload 差为 +478.25 B，其中 A 项 +404.75（84.6%）、YUV 项 +73.5（15.4%）。
- **但全流体积主项仍是 YUV**：Y/U/V 共 92.63% payload；A 占 7.37%。因此不能写成“r11a12 码流主要是 A 成本”；准确表述是“体积是 YUV 主导，失败增量是 A 相对不足主导，YUV 也小超 QOY3 73.5 B”。
- 固定头尾优势 −9 B 和补零 +0.75 B 已量化，不能忽略也不算大。

### 2.5 二值 A 是否足以支持专用码？

- **不足够**。144 个设计项中 `alpha_unique≤2` 共 10 项，9 胜 1 负；恰好 2 值的 8 项仍是 7 胜 1 负。旧119：6/6 全胜（含 4 个恰好 2 值）；新25：4 个二值项中 r11a09（−32977 B）、r11a19（−3938 B）、r11a22（−4852 B）均胜，仅 r11a12（+470 B）负。
- r11a12 的 A 成本并非“两个值本身”造成的不可压缩：它有 982 个边界像素、335 个混合 16×16 满块和 10 个混合短尾，gap8 在 A 上 0 次选择，A 走的是 legacy GH/UP、zero-RUN、行 REPEAT_RUN。要判断是否值得专用码，还需更广样本、边界/块代价证据与语法评估；本轮仅做分析、不新增语法，也不提出专用码。
- 这个结论只针对“因为 alpha 仅两种值就新增专用码”的推断；不否定继续优化通用 A 路径或其它通用机制，但那超出本轮范围。

## 3. 14 个失败项逐项表

> 说明：表中 bits 均为候选实际 0x15 流的解析值；`YUV bits = Y+U+V`，`A bits` 为末平面全分辨率 A。QOY4/QOY3 均为实际编码字节。`marginal = QOY4−QOY3`；`QOY αchunk` 为 QOY4 流中 alpha chunk 实测字节；`joint = marginal − αchunk`。

### 3.1 实际字节、边际与候选平面 bits

| 项 | 实际 B | QOY4 B | ΔB | QOY3 B | marginal B | QOY αchunk B | joint B | YUV bits | A bits | A占payload |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| real_icon_ignore | 4810 | 4707 | +103 | 2853 | 1854 | 1854 | 0 | 22602 | 15783 | 41.1176% |
| real_icon_ribbon | 16232 | 14250 | +1982 | 9017 | 5233 | 5233 | 0 | 78937 | 50812 | 39.1618% |
| real_icon_family | 19762 | 15913 | +3849 | 10182 | 5731 | 5724 | 7 | 102659 | 55332 | 35.0222% |
| syn_icon_antialiased | 34409 | 29639 | +4770 | 21269 | 8370 | 7478 | 892 | 238083 | 37079 | 13.4753% |
| r10a31 | 12096 | 12083 | +13 | 10302 | 1781 | 1757 | 24 | 80981 | 15693 | 16.2329% |
| r10a33 | 8802 | 8392 | +410 | 6749 | 1643 | 1643 | 0 | 54976 | 15352 | 21.8291% |
| r10a37 | 11238 | 10876 | +362 | 9382 | 1494 | 1494 | 0 | 75726 | 14083 | 15.6811% |
| r10a41 | 8895 | 8264 | +631 | 6651 | 1613 | 1613 | 0 | 55655 | 15412 | 21.6866% |
| r10a42 | 13411 | 13244 | +167 | 11270 | 1974 | 1973 | 1 | 89452 | 17745 | 16.5536% |
| r10a44 | 12467 | 12196 | +271 | 10201 | 1995 | 1941 | 54 | 83125 | 16522 | 16.5805% |
| r10a52 | 9627 | 8629 | +998 | 6704 | 1925 | 1925 | 0 | 58650 | 18276 | 23.7579% |
| r10a54 | 6612 | 6345 | +267 | 4994 | 1351 | 1351 | 0 | 38815 | 13986 | 26.4881% |
| r10u07 | 6285 | 5992 | +293 | 98 | 5894 | 3652 | 2242 | 89 | 50086 | 99.8226% |
| r11a12 | 11496 | 11026 | +470 | 10584 | 442 | 442 | 0 | 85084 | 6774 | 7.3744% |

### 3.2 精确加和分解（单位 B；由实际 bits / 实际 QOY 字节算出）

| 项 | 候选 YUV − QOY3 非固定 | 候选 A − marginal | 候选 A − QOY αchunk | 头尾固定差 | 补零 | 重算 Δ / 实际 Δ |
|---|---:|---:|---:|---:|---:|---:|
| real_icon_ignore | −5.750 | +118.875 | +118.875 | −11.000 | +0.875 | 103.0 / 103 |
| real_icon_ribbon | +872.125 | +1118.500 | +1118.500 | −9.000 | +0.375 | 1982.0 / 1982 |
| real_icon_family | +2672.375 | +1185.500 | +1192.500 | −9.000 | +0.125 | 3849.0 / 3849 |
| syn_icon_antialiased | +8513.375 | −3735.125 | −2843.125 | −9.000 | +0.750 | 4770.0 / 4770 |
| r10a31 | −157.375 | +180.625 | +204.625 | −11.000 | +0.750 | 13.0 / 13 |
| r10a33 | +145.000 | +276.000 | +276.000 | −11.000 | 0.000 | 410.0 / 410 |
| r10a37 | +105.750 | +266.375 | +266.375 | −11.000 | +0.875 | 362.0 / 362 |
| r10a41 | +327.875 | +313.500 | +313.500 | −11.000 | +0.625 | 631.0 / 631 |
| r10a42 | −66.500 | +244.125 | +245.125 | −11.000 | +0.375 | 167.0 / 167 |
| r10a44 | +211.625 | +70.250 | +124.250 | −11.000 | +0.125 | 271.0 / 271 |
| r10a52 | +649.250 | +359.500 | +359.500 | −11.000 | +0.250 | 998.0 / 998 |
| r10a54 | −120.125 | +397.250 | +397.250 | −11.000 | +0.875 | 267.0 / 267 |
| r10u07 | −64.875 | +366.750 | +2608.750 | −9.000 | +0.125 | 293.0 / 293 |
| r11a12 | +73.500 | +404.750 | +404.750 | −9.000 | +0.750 | 470.0 / 470 |

- 读法：`候选 A − marginal` 是本报告用于与 QOY 边际对照的项；`候选 A − QOY αchunk` 是相对于 QOY 实际 alpha chunk 的差。两者之差就是 joint（如 `r10u07` 2608.75−366.75=2242；`syn_icon_antialiased` −2843.125−(−3735.125)=892）。正数=候选更大，负数=候选更小。
- `候选 YUV − QOY3 非固定`：与 QOY3 的 colour+RUN+alpha(0) chunk 字节比，不含 QOY 22 B 固定头尾；这样才与候选“无固定头尾的 YUV bits/8”可比。

### 3.3 块/行结构与主因归类

> 行包络：0x15 只有 **CODED_ROW / REPEAT_RUN / CONST_RUN** 三种。**整行复制上一行就是 REPEAT_RUN 令牌（前缀 10）**，0x15 没有另一个独立的逐行 COPY 位；下表 `COPY(REPEAT_RUN)` 列给出整行复制的行数（括号内为 REPEAT_RUN 令牌次数）。CONST_RUN 列为常量行数（括号内为令牌次数）。CODED_ROW=其余编码行。行内 zero-RUN 是块级 RUN token（tag15+ext0），不要与行级 REPEAT_RUN 混淆。
> `legacy LEFT` 含两类：非零残差 GH 块 tag>0，以及零残差 4-bit tag0 块（包括 flush 的 tag0 余数完整块与全零短尾）。`zero-RUN token/块` 只计实际 RUN token 覆盖的块；全部零残差完整块 = RUN 覆盖块 + legacy tag0 完整余数块（工具 stats 的 zero_run_blocks 口径）。

| 项 | gap8 块 总 (full/tail; L/U) | 旧 LEFT 总 (非零/tag0) | 旧 UP | zero-RUN token/块 | 行 CODED / COPY(REPEAT_RUN)行(次) / CONST行(次) | 主因归类（由 3.2 实际项比较） |
|---|---:|---:|---:|---:|---|---|
| real_icon_ignore | 551 (551/0; 423/128) | 555 (114/441) | 156 | 40/160 | 284 / 4(4) / 0(0) | A 超额为主（YUV 略优，固定头尾回补后净 +103） |
| real_icon_ribbon | 1986 (1986/0; 1200/786) | 4445 (661/3784) | 1344 | 380/1793 | 718 / 50(8) / 0(0) | A（+1118.5）与 YUV（+872.1）双高，A 稍大 |
| real_icon_family | 3228 (3228/0; 1774/1454) | 2969 (168/2801) | 564 | 469/2175 | 670 / 2(2) / 96(4) | YUV 为主（+2672.4），A 次要（+1185.5；joint 7） |
| syn_icon_antialiased | 1648 (1648/0; 922/726) | 6497 (1872/4625) | 3368 | 1554/13287 | 969 / 196(1) / 371(8) | YUV 为主（+8513.4）；A 大幅回补（−3735.1；joint 892） |
| r10a31 | 398 (329/69; 177/221) | 872 (575/297) | 616 | 96/482 | 356 / 2(2) / 2(2) | A 超额（+180.6）几乎抵消 YUV 节省（−157.4）；近边界 +13 |
| r10a33 | 342 (290/52; 163/179) | 1228 (510/718) | 534 | 56/296 | 360 / 0(0) / 0(0) | A 为主（+276），YUV 次要（+145） |
| r10a37 | 357 (291/66; 188/169) | 950 (610/340) | 501 | 81/416 | 334 / 0(0) / 26(8) | A 为主（+266.4），YUV 次要（+105.8） |
| r10a41 | 348 (284/64; 167/181) | 1199 (480/719) | 549 | 57/304 | 360 / 0(0) / 0(0) | YUV（+327.9）与 A（+313.5）混合，YUV 略大 |
| r10a42 | 433 (368/65; 206/227) | 969 (612/357) | 600 | 88/390 | 359 / 1(1) / 0(0) | A 为主（+244.1），YUV 略优（−66.5） |
| r10a44 | 357 (287/70; 152/205) | 1057 (746/311) | 465 | 85/441 | 348 / 0(0) / 12(8) | YUV 为主（+211.6），A 次要（+70.25；joint 54） |
| r10a52 | 561 (534/27; 281/280) | 1193 (351/842) | 506 | 27/108 | 356 / 0(0) / 4(4) | YUV 为主（+649.25），A 次要（+359.5） |
| r10a54 | 307 (307/0; 170/137) | 1411 (330/1081) | 578 | 0/0 | 345 / 3(1) / 12(8) | A 为主（+397.25），YUV 略优（−120.1） |
| r10u07 | 738 (738/0; 584/154) | 1162 (16/1146) | 627 | 890/39478 | 271 / 145(5) / 3184(5) | A 主导（payload 99.82%）；QOY 边际含 joint 2242，A vs marginal +366.75 但 vs αchunk +2608.75 |
| r11a12 | 299 (279/20; 112/187) | 2027 (800/1227) | 829 | 70/405 | 439 / 71(35) / 30(10) | A 超额为主（+404.75），YUV 次要（+73.5）；二值 A 非充分证据 |

- 14 项合计实际候选 176,142 B，对 QOY4 161,556 B 多 14,586 B（只是这 14 个已知失败项之和，不能当全集/总体率）。合计 QOY3 120,256 B；gap8 块 11,553；legacy LEFT 26,534；legacy UP 11,237；zero-RUN token 3,893（RUN 覆盖 59,735 块；全部零残差完整块 76,468）。
- 14 项全部实际使用 gap8；并不存在“gap8 对小图完全无效”。r11a12 的 gap8 全在 YUV，A 为 0，是一个要写进设计判断的实际结构事实。

## 4. 共性与差异：旧大图 / 旧小图 / 轮十小图 / r10u07 / 新小图

### 4.1 结构分组（只按尺寸/来源与结构分组，不按结果挑图）

| 组 | 项 | 候选 B 合计 | QOY4 B 合计 | ΔB 合计 | YUV 项合计 B | A−marginal 合计 B | 固定头尾合计 | 补零合计 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 旧45大图（ribbon/family/syn） | 3 | 70403 | 59802 | +10601 | +12057.875 | −1431.125 | −27 | +1.250 |
| 旧45小图（ignore） | 1 | 4810 | 4707 | +103 | −5.750 | +118.875 | −11 | +0.875 |
| 轮十小图 new_reaction_small（8×120×120） | 8 | 83148 | 80029 | +3119 | +1095.500 | +2107.625 | −88 | +3.875 |
| 轮十补充大尺寸稀疏（r10u07 2480×1200） | 1 | 6285 | 5992 | +293 | −64.875 | +366.750 | −9 | +0.125 |
| 新25小图（r11a12 152×180） | 1 | 11496 | 11026 | +470 | +73.500 | +404.750 | −9 | +0.750 |

- 各组加和均精确等于该组 Δ（见 `failures14_breakdown.csv` 逐项加和）。固定头尾：旧45小图/轮十小图 header7→−11 B，其余 header9→−9 B；补零为正的小项。

### 4.2 观察与差异

- **旧45大图（ribbon 256²、family 256²、syn 512²）**：alpha 取值多（unique 24 / 244 / 202），A 占 payload 13.5%–39.2%；但三图合计 YUV 项 **+12057.9 B** 是主导，A 项净 **−1431.1 B**（其中 syn 的 A 比 QOY 边际低 3735.1 B，抵消了 ribbon/family 的 A 超额）。逐项看 ribbon 是 A+YUV 双高，family/syn 是 YUV 主导。不能把旧大图简单归成“A 成本主导”。
- **旧45小图 real_icon_ignore（96²）**：alpha 7 级、透明 78.65%；A 占 41.1% payload；A 项 +118.9 B 是唯一正的大项，YUV 项 −5.75 B、固定头尾 −11 B 只能部分回补，净 +103 B。gap8 551 块、legacy LEFT 555（其中 441 个 tag0 零块）、legacy UP 156、zero-RUN 40 token/160 块。
- **轮十小图 8×120×120**：alpha unique 196–240，partial alpha 4.78%–9.85%，透明 26.8%–62.9%；A 占 payload 15.7%–26.5%。合计 A 项 **+2107.6 B** 大于 YUV 项 **+1095.5 B**，8 项中 5 项 A 项大于 YUV 项（r10a31/33/37/42/54），3 项 YUV 更大或混合（r10a41 混合，r10a44/52 YUV 主导）。它们的 A 边际 joint 多数为 0，少数 1–54 B；即 A 项基本就是 A 平面相对 QOY alpha chunk 的差。这 8 项共有 56 个 CONST_RUN 行（30 个 CONST_RUN 令牌），分布在 r10a31（2 行/2 令牌）、r10a37（26/8）、r10a44（12/8）、r10a52（4/4）、r10a54（12/8）；r10a33/r10a41/r10a42 没有常量行。REPEAT_RUN 共 6 行（4 个令牌）：r10a31 2 行/2 次、r10a42 1/1、r10a54 3/1，其余 0。
- **轮十补充 r10u07（2480×1200）**：alpha 17 级、95.58% 透明；QOY3 仅 98 B（YUV 基本常量），候选 YUV 89 bits（11.125 B）反而比 QOY3 非固定 76 B 少 64.875 B；候选 A 50086 bits=6260.75 B，占 payload **99.82%**；QOY4−QOY3=5894 B，但 QOY4 实际 alpha chunk 3652 B（A18×642 + A42×9 + A48×470）、joint=2242 B（QOY4 RUN 2311 B vs QOY3 69 B）。所以它的失败几乎全是 A 平面相对 QOY 的 alpha+联合游程成本；`A−marginal` 只有 +366.75 B，但 `A−αchunk` 是 +2608.75 B — 若把 marginal 当纯 A 会低估候选 A 的巨大差距。候选 A 的 zero-RUN token 890 个覆盖 39478 块、legacy LEFT 1162（16 非零、1146 tag0）、legacy UP 627；gap8 738 全在 A。
- **新25小图 r11a12**：唯一新集失败，alpha 二值；A 仅占 payload 7.37%，A 项 +404.75 B 是增量主因，YUV 项 +73.5 B 也正；固定 −9、补零 +0.75。与旧小图/轮十小图不同，它不是多级抗锯齿 alpha，而是 47.13% 透明/52.87% 全不透明的硬边 alpha；A 平面实际不用 gap8，由 legacy GH/UP + zero-RUN + REPEAT_RUN 组成。
- **共性**：小图的失败增量大多可归到 A 平面相对 QOY alpha 成本（A−marginal）的正超额，YUV 项在不少项上也正（候选 YUV 对 QOY3 的窄位宽差分模型没有优势，或略差）；固定头尾/补零只是 B 级回补。**差异**：旧45大图中 family/syn 是 YUV 主导、syn 的 A 还远优于 QOY 边际；r10u07 是极端稀疏 A 平面主导；r11a12 是二值 A、A 占比最低但相对 A 成本超额仍主导失败增量。

## 5. 结论、设计含义与限制

1. **不新增专用二值 A 码**：144 项中 10 个二值 alpha 项 9 胜 1 负，r11a12 的 A 平面 gap8=0、边界/混合块仍多；二值仅是颜色取值数，不是成本或语法需求的充分证据。
2. **不要把 QOY4−QOY3 当纯 A 成本**：14 项中 6 项 joint>0（family 7、syn 892、r10a31 24、r10a42 1、r10a44 54、r10u07 2242 B）；其中 r10u07 若用 marginal 会把候选 A 的 2608.75 B 相对 αchunk 差距缩成 366.75 B。报告同时列 `A−marginal` 与 `A−αchunk`，并给出精确加和。
3. **优化优先级若继续做（仅基于设计集诊断，不构成实现建议）**：旧45大图看 YUV 颜色平面相对 QOY3 的缺口；旧45小图/轮十小图与 r11a12 看 A 平面相对 QOY alpha 成本；r10u07 看 A 平面稀疏结构与 QOY 联合游程的权衡。不能从这 14 项反推总体收益，也不在本轮实现任何新语法。
4. **限制**：全部为已有设计集的事后失败项分析，不是盲留出；新 25 只含软件随附/开源图形，`continuous` 仅 1 项，无自然透明图/角色立绘样本；14 项合计不代表全集码率；所有实际流均在 ignored build；原计划仅覆盖四平面 YUVA420P，4:4:4/4:2:2 未实现；无性能/SIMD/CUDA 结论；无 `packed`/`hybrid` 实现或实际码流。

## 6. 交付物与复跑

- 报告：`research/qoi-next/alpha-yuva12/REPORT.md`（本文件）；过程草稿已清理，结论与证据以报告/results为准。
- 结果：`results/failures14_breakdown.csv`（14 行全量账本）、`results/plane_accounting.csv`（56 行）、`results/stream_totals.csv`、`results/reencode_check.csv`、`results/stream_accounting_check.json`、`results/qoy_chunk_breakdown.csv`、`results/qoy_chunk_counts.json`、`bin/qoi-next-research/build-alpha-yuva12/qoy_actual14.csv`（ignored build，原始 QOY 长度）、`results/items14_meta.csv`、`results/items14_raw_sha256.csv`、`results/all144_binary_alpha_context.csv`、`results/summary.json`、`results/r11a12_detail.json`、`results/audit.json`、`results/SHA256SUMS.txt`。
- 源码/脚本：`src/build_tools.sh`、`src/reencode_candidate.py`、`src/analyze_streams.py`、`src/qoy_chunks.py`、`src/summarize.py`、`src/r11a12_detail.py`、`src/audit.py`、`src/make_items.py`、`src/encode_qoy.sh`。
- 复跑顺序（WSL，仓库根）：`bash research/qoi-next/alpha-yuva12/src/build_tools.sh`；`python3 src/make_items.py`；`python3 src/reencode_candidate.py`；`bash src/encode_qoy.sh`；`python3 src/analyze_streams.py`；`python3 src/qoy_chunks.py`；`python3 src/summarize.py`；`python3 src/r11a12_detail.py`；`python3 src/audit.py`。原始 raw/编译物/生成的流只在 ignored `bin/qoi-next-research/build-alpha-yuva12/`。
- 最终审计：`results/audit.json` 为 `all_passed=true`：14 项 reencode bytes/SHA/decode raw 全过；14 项逐位账本全过；14 项 QOY 流解析；14 项 delta 精确重算；r11a12 A gap8=0、QOY alpha chunk 442、marginal 442；二值 alpha 背景 144 项统计一致。
