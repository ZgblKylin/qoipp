# QNC2 规范 §3.4 编码选择草案（copy799，第十三轮）

- 状态：提案/草案，仅存在于 research/qoi-next/copy799/。未修改正式规范 research/qoi-next/qnc2-spec12/QNC2-spec.md 或 review-rate12 构建版。
- 基线：research/qoi-next/qnc2-spec12/QNC2-spec.md（§3.4，第 103–109 行）。补丁 spec_3_4_copy799.patch 在该文件第 109 行后插入下面一段；合入后须重建 QNC2-spec.print.html / QNC2-spec.pdf 并复核打印公式。
- 依据：实际完整流 148 项验证（144 设计集 + 4 新项单列）与独立 bit 级策略审计 0 违规；详见 REPORT.md。

## 新增段落（插入 §3.4 第 109 行之后）

**RGBA 短 RUN 的编码选择扩展（copy799 候选；只约束编码器，解码语法/错误码不变）。** 在 RGBA（`0x24`）中，把一段挂起 RUN 的连续完整组（每组 `changes==0`，即 8 像素均等于当前 prev）另行记录 `all_up`：段首组取 `y>0 && row_bytes≤49152 && 本组 8 像素字节==上一行同 x 8 像素`；段内后续组取「此前 all_up 且本组满足同条件」之与。挂起 RUN 在遇 `changes>0` 完整组、行末或短尾前 flush 时：若该 pending 段组数 `L∈{1,2,3}` 且 `all_up` 为真，则不写 RUN token，改为写 `L` 个 COPY_UP（每个 3 bit，合计 3L bit）；否则仍写一个覆盖 `L` 组的 RUN token。达到 256 组时仍按原规则先 flush 一个 256 组 RUN（该 256 组块不转 COPY_UP），并以当前组开启新 pending 段、重新计算 `all_up`。RGB、`y==0`、`row_bytes>49152`、任一组未逐字节匹配上一行、或 `L≥4` 时保持原 RUN；原有 `changes>0` 的 `equal_up`→COPY_UP 规则不变。被替换段的每组像素均等于当前 prev，解码 COPY_UP 的复制与普通更新对 `color/prev/hint/tab2` 均为 no-op，`left` 与 RUN 同为段末像素；因此所有解码规则、错误条件与最短约束不变。位成本：`L=1/2/3` 的 COPY_UP 为 3/6/9 bit，严格小于 RUN 的 10 bit；`L≥4` 保持 RUN（10 bit 优于 ≥12 bit），故不会增加任一完整组的位成本；规则固定、不逐图选择。

## 不变项

- 解码器 D、所有 profile 的语法、错误码与边界检查不变；不新增 opcode。COPY_UP 前缀 111 与 y>0/row_bytes≤49152 的现有解码检查原样保留。
- §3.4 中 `changes>0` 且 `equal_up` 的 COPY_UP 规则不变（本扩展只作用于挂起 RUN 的 `changes==0` 完整组段）。
- RGB、I420、YUVA420P 不变；短尾不变（短尾不是完整组，仍按原规则）。
- 解码器仍须接受 RUN 与 COPY_UP 两种合法编码；本规则只约束规范编码器，不要求非最短流被拒绝，也不改变任何负向状态。
- 不逐图选择：对满足条件的 1–3 组段固定替换，对不满足或 ≥4 组段固定保留 RUN。

## 位成本与状态

- L=1/2/3：COPY_UP 合计 3/6/9 bit，严格小于 RUN 的 10 bit；L≥4：RUN 10 bit 优于 COPY_UP 3L≥12 bit，保持 RUN。故不会增加任一完整组的位成本；总流字节不会变大（实测 144 项 137 小 7 平 0 大）。
- 被替换段的像素均等于当前 prev：解码 COPY_UP 逐像素复制上一行后执行普通更新，因 v==prev 不写 color/hint/tab2、prev 不变；RUN 不改表。两者段末状态完全一致，left 同为段末像素。
- 达到 256 组上限时先 flush 一个 256 组 RUN（不可能转 COPY_UP），之后的新 pending 段才按 L=1..3 判定；例如 257 组全匹配可写 RUN(256 组)+COPY_UP(1 组)。

## 合入前仍需

- 由 spec13/lead 决定是否接纳为规范 E 规则；若接纳须同步改源文并重建 PDF/HTML，不能只改派生文件。
- 性能不含在本草案结论内：新增每 RGBA 完整组的上一行 32 字节比较，吞吐/读取代价由 perf13 最终计时；本文件不宣称速度。
