# VERIFY11 — 第十一轮独立复核报告

任务：`task-61`（timeline `tree=tree-63731d7c648bbd7a`，分支 `feat-qoi-next`，基线提交 `17a3a38`）。
唯一写范围：`research/qoi-next/round11-verify/` 与 ignored `bin/qoi-next-research/round11-verify/`。未 stage/commit；未修改旧目录或实现者目录；编译物/实际流/临时产物只在 ignored build。

数据集说明：**旧 45 与第十轮新 74（主组 61 + 补充 13）都是设计集，复用选型，绝不是新留出。** 本复核不做性能/SIMD/CUDA 结论。所有新实际流都是实现者按 FORMAT 生成、本复核从零独立解码并重编码对拍的对象。

## 0. 结论摘要

| 项目 | 结论 |
|---|---|
| ① 独立 oracle 复算 | 自写 `oracle11.cpp`，与 `review-rate10/rate.csv` **27 列 × 119 项全部一致，0 mismatch**；没有执行或复制 `rate.ps1` 作为 oracle（只读它作文字口径说明并对 CSV 对账） |
| ② RGBA11 实际流 | **357/357** 正式流（b6/b8/b10 各119）独立解码 raw 逐字节相等、独立重编码 stream 逐字节相等；另旧 `0x04` base 119 流也 119/119 通过（合计 **476/476**）。逐项字节=rate.csv cache64/cache256/cache1024；SHA-256 与实现者 476/476 一致 |
| ② YUVA11 实际流 | **119/119** 独立解码 raw 相等、独立重编码 stream 逐字节相等；逐项 total=rate.csv all_gap8；总 **21,851,087 B**；vs QOY4 **106胜/0平/13负**；SHA 与实现者 119/119 一致 |
| ③ 负向/边界 | **146 个 crafted 用例**（独立解码器 + 实现者解码器 + 旧解码器断言全部命中预期）+ 实际流 sweep（RGBA 476×3、YUVA 119×3，逐项双向解码 0 bad）+ padding 12 例全部 ERR_PADDING + 11 个合成正例（编码器互等、双向回环）全部通过；**无实现差异** |
| ④ 上游重建交叉 | 用 `third_party/qoy.h` 重编 QOY4/QOY3、`third_party/qoi.h` 重编 QOI：长度 QOY4/QOY3/QOI 各 119/119 = rate 列；published SHA：QOI 119/119、QOY4 119/119、QOY3(old45) 45/45 全匹配 |
| prefix11 交叉核对 | 明确是 **CSV/源码声明交叉检查，不是独立重跑其 encoder**：21/21 检查通过；gap8 实际流 SHA/bytes 119/119 与本复核独立计算的实际流一致 |
| 差异 / 未确认 | 未发现实现偏差。仅一处叙述口径：新 74 的 QOY3 经上游实际编码验证 **74/74 等于 rate.csv 的“估算”值**，可升级为实测。prefix11 计数器/阶段峰值未独立复测（见 §7） |

## 1. 独立 oracle：定义与结果

源码：[oracle11.cpp](oracle11.cpp)；对账：[check_oracle.py](check_oracle.py)、[oracle_check.json](oracle_check.json)；复算全表：[oracle11_recomputed.csv](oracle11_recomputed.csv)。只依据 REVIEW 文字、container10/rgba10/yuva10 FORMAT 与上游 QOY/QOI 规则实现，不调用 `rate.ps1`。

### 1.1 列定义（实际列 vs 估算列）

- `qoy4` / `qoy3` / `qoyAbytes`：上游 QOY4/去 A 的 QOY3 的**实际字节长度**口径；`qoyAbytes` 是 alpha chunk 显式字节和（QOY 的 alpha 字节，不是 QOY4−QOY3）。A 会触发 run 切线，因此 `qoy4−qoy3` 在 **104/119** 项上≠`qoyAbytes`，未混为一列。`qoy3` 新74 在 REVIEW 被称为估算；本轮以原版 `third_party/qoy.h` 实际编码 119 项验证，新74 **74/74 实际=估算（差0）**，详见 §2。
- `Ybits,Ubits,Vbits,Abits`：0x0D ROW RUN 四平面 payload 位成本口径（不是 YUVA10 0x05 baseline 的 1-bit COPY 行）——行均非 0x0D 的替代“成本”，而是逐项与 `yuva` 总字节一致的成本计数；`yuva = header + ceil(sum bits/8) + 4 CRC`。
- `yuva`：0x0D ROW RUN（container10 既有 profile）总字节；本轮与 round10 实际 0x0D 合计 22,324,999 对账。
- `qoi4`：上游 QOI RGBA 实际字节（标准 qoi.h；含 14B 头+8B 结束标记）。
- `rgba`：0x04 RGBA10（无第二表）总字节，本轮 base 实际流 119 项确认。
- `cache64/cache256/cache1024`：分别新增 64/256/1024 槽第二表、总码长 10/12/14 bit 的**码长成本估算**。本轮已有三个正式实际流，119 项实际总字节全部等于该三列（升级为实测对该估算）。
- `cache256linear`：原 QOI 哈希低 8 位、256 槽线性第二表 12-bit 对照（仅估算）。`cache256_no17`：256 槽但禁用 REF17 的消融策略（仅估算；实现者另有 no17 实际流，见 §4.4）。
- `rehash64`：不新增表、仅把原 64 槽哈希换成乘法高 6 位并同步 hint 的对照（仅估算）。
- `colorsCapped`：RGBA 唯一完整值计数（仅统计，封顶 65536；非编码状态）。
- `A_gap8`：在 0x0D baseline 上仅 A 平面换成 gap8 的**估算总字节**；`all_gap8`：四平面均允许 gap8 的估算（本轮 0x15 实际 119/119 = 此列，成为实际）；`A_packed/all_packed/A_hybrid/all_hybrid` 仍是估算消融列（**没有实际码流语法**，不当作实际）。
- All `all_*` estimates include 9-bit escape + 1-bit predictor = 10 bit prefix, gamma(g+1), 8-bit nonzero for gap8/packed/hybrid as defined in review text/rate.ps1口径；oracle 逐项复算与 rate.csv 完全一致。

### 1.2 逐列对照（rate.csv 与 oracle 的列合计相同；119 行全部 0 mismatch）

|列|合计|mismatch|列|合计|mismatch|
|---|---:|---:|---|---:|---:|
|qoy4|27,562,904|0|qoy3|22,135,623|0|
|qoyAbytes|5,102,056|0|Ybits|106,649,781|0|
|Ubits|18,795,500|0|Vbits|20,085,780|0|
|Abits|33,056,788|0|yuva|22,324,999|0|
|qoi4|51,415,307|0|rgba|40,530,798|0|
|cache64|39,550,717|0|cache256|38,428,022|0|
|cache1024|37,933,204|0|rehash64|40,607,071|0|
|cache256linear|38,632,085|0|cache256_no17|38,596,730|0|
|colorsCapped|1,094,959|0|A_gap8|22,162,194|0|
|A_packed|22,164,666|0|A_hybrid|22,150,241|0|
|all_gap8|21,851,087|0|all_packed|21,595,798|0|
|all_hybrid|21,701,314|0| | | |

（另 item/group/w/h 四列也逐格一致，共 27 列 ×119=3213 个单元格一致。）

### 1.3 oracle 的胜平负（按 rate.csv 列定义；非性能结论）

|比较|胜/平/负|比较|胜/平/负|
|---|---:|---|---:|
|rgba vs qoi4|94/0/25|cache64 vs qoi4|119/0/0|
|cache256 vs qoi4|119/0/0|cache1024 vs qoi4|119/0/0|
|cache256linear vs qoi4|119/0/0|cache256_no17 vs qoi4|118/0/1|
|rehash64 vs qoi4|102/0/17|all_gap8 vs qoy4|106/0/13|
|all_packed vs qoy4|105/0/14|all_hybrid vs qoy4|106/0/13|
|yuva(0x0D) vs qoy4|57/0/62|A_gap8 vs qoy4|70/0/49|
|all_gap8 vs yuva|116/3/0|all_packed vs yuva|117/2/0|
|all_hybrid vs yuva|117/2/0|A_gap8 vs yuva|110/9/0|

## 2. QOY/QOI 上游重建与 SHA 交叉

源码：[qoy_actual.c](qoy_actual.c)、[qoi_recon.c](qoi_recon.c)、[check_upstream_recon.py](check_upstream_recon.py)；结果：[qoy_actual_check.json](qoy_actual_check.json)、[upstream_reconstruction.json](upstream_reconstruction.json)。重建字节放在 ignored `bin/qoi-next-research/round11-verify/recon/{qoy4,qoy3,qoi}/`，只在 ignored build。

- QOY4/QOY3 实际编码：用原版 `third_party/qoy.h`（QOY_FORMAT_YCBCR420A，按 §4 块交织输入：4/6 通道分别 10/6 B block + 非 alpha 尾部 4B），`qoy_actual.c` 全 119 项（源 YUVA raw，QOY3 为去 A 的 channels=3）。
- 结果：`qoy4` 119/119、`qoy3` 119/119、`qoi` 119/119 长度 = rate.csv 对应列；新74 QOY3 的实际长度与 rate.csv 差值 **min=0,max=0,74项全0**。
- published SHA：QOI old45 45/45 + new74 74/74 =119/119；QOY4 同 45/45+74/74=119/119；QOY3 old45 45/45（new74 无已发布 SHA，本复核已计算其 SHA 并存入 JSON，仅长度对账）。
- 结论：rate.csv 的 QOY4/QOI 数据可由上游重建的 SHA 交叉；QOY3 新74 不再只是“估算”，实际编码相同。该口径修正只涉及文字/标签，不涉及任何实现或字节。

## 3. RGBA11 实际流独立验证

源码：[rgba11_indep.cpp](rgba11_indep.cpp)（仅按 [rgba11/FORMAT.md](../rgba11/FORMAT.md) + container10 外壳从零编写，未调用/复制实现者解析器）；汇总：[rgba11_summary.json](rgba11_summary.json)、[rgba11_verification.csv](rgba11_verification.csv)。

独立实现内容：QNC2 shell（magic/flags/最短 ULEB/长度/尾随/补零/CRC）、RGBA 全路径状态（color[64]、hint、t2[b]、prev、left）、GW8 像素交织残差、RUN、MASK、COPY_UP、短尾、INDEX/DIFF/LUMA/RGB/RGBA/REF17/INDEX2 的全部编码/解码；错误码含 ERR_FLAGS/ERR_UNSUPPORTED/ERR_GRAMMAR/ERR_RUN/ERR_PREFIX/ERR_PADDING/ERR_CRC/ERR_TRAILING/ERR_TRUNCATED 等。

|配置|n|实际总字节|rate 目标列/总量|逐项=rate|decode raw=|reencode=实际流|raw SHA=实现者|stream SHA=实现者|实现者actual/payloadbits=|vs QOI4 胜/平/负|
|---|---:|---:|---|---:|---:|---:|---:|---:|---:|---:|
|base 0x04|119|40,530,798|rgba / 40,530,798|119|119|119|119|119|119|94/0/25|
|b6 0x1C|119|39,550,717|cache64 / 39,550,717|119|119|119|119|119|119|119/0/0|
|b8 0x24|119|38,428,022|cache256 / 38,428,022|119|119|119|119|119|119|119/0/0|
|b10 0x2C|119|37,933,204|cache1024 / 37,933,204|119|119|119|119|119|119|119/0/0|

- 合计 476 条流全部独立 decode raw 与实现者 raw 逐字节一致，独立 reencode 输出与 `build-rgba11/streams/{base,b6,b8,b10}/<id>.qnc2` 逐字节一致；SHA-256 与实现者 `raw_inputs.csv`/`streams_sha256.csv`/`comparison.csv` 全部一致，payload_bits 也一致。
- b8 子集总量：old45=30,582,983 B；main61=7,640,489 B；supplement13=204,550 B（合计 38,428,022）。b6/b10 的逐项也都是 rate 目标 119/119。
- 旧 0x04 无第二表的 `base` 119 条也作为历史回归：独立解码/重编码/长度/SHA 全通过，总量=rate.csv `rgba`=40,530,798。

## 4. YUVA11 0x15 实际流独立验证

源码：[yuva11_indep.cpp](yuva11_indep.cpp)（仅按 [yuva11/FORMAT.md](../yuva11/FORMAT.md) 从零实现：QNC2 shell、ROW RUN 行包络（CODED_ROW/REPEAT_RUN/CONST_RUN + gamma）、四平面 Y/U/V/A 全分辨率 A、GH 定宽/Rice/tag14/旧 UP、zero-RUN、短尾；0x15 的 tag15→ext1→inner15→pred1 gap8 及其 gamma/残差/错误边界）。未读取/复制实现者解析器。汇总：[yuva11_summary.json](yuva11_summary.json)、[yuva11_verification.csv](yuva11_verification.csv)。

|项目|结果|
|---|---|
|实际流条数|119/119（`build-yuva11/streams/<id>.qnc2`）|
|独立 decode raw = 原 raw|119/119|
|独立 reencode 逐字节 = 实际流|119/119|
|逐项 total = rate.csv all_gap8|119/119（delta 全 0）|
|总字节|**21,851,087 B**（rate all_gap8 合计 21,851,087）|
|vs QOY4|**106胜 / 0平 / 13负**；old45 41/0/4（14,249,964 B），main61 53/0/8（7,409,028 B），supplement13 12/0/1（192,095 B）|
|vs round10 0x0D（22,324,999 B）|更小 116 / 相等 3 / 更大 0；净省 **473,912 B**|
|raw SHA = 实现者|119/119|
|stream SHA = 实现者|119/119|
|payload_bits / total_bytes = 实现者 CSV|119/119 / 119/119|
|16 个行/块/gap8 统计列 = 实现者 CSV|**全部 119/119，0 mismatch**|

16 列总计（本复核独立解码统计，定义与实现者 comparison.csv 对齐）：coded_rows 163,511；const_rows 36,641；repeat_rows 6,030；const_runs 802；repeat_runs 743；full_blocks 8,674,147；tail_blocks 33,314；zero_run_blocks 4,494,432；legacy_left_blocks 2,297,937；legacy_up_blocks 1,460,653；**gap8_blocks 454,439 = full 452,065 + tail 2,374；gap8_left 181,267 + gap8_up 273,172；gap8_nonzero_samples 1,822,857**。仅 `syn_flat_transparent`、`syn_flat_semitransparent` 两项 gap8_blocks=0。

注：`zero_run_blocks` 口径为“全零 LEFT 完整块”（含 0x0D 的 RUN token 覆盖块 + 以 tag0 GH 发出的全零块），与实现者统计一致；不是单指 RUN token 数（本复核独立解码最初按 RUN token 统计得到较小值，已对齐到 FORMAT 的 zero-LEFT-block 语义后 119 项全等）。

### 4.4 no17 消融实际流（可选，独立解码）

`check_no17.py` → [rgba11_no17_ablation.json](rgba11_no17_ablation.json)：对 `build-rgba11/streams/ablation_no17_b8/` 119 条（同 0x24 语法、仅编码器策略 no17，非正式配置）用本复核 `rgba11_indep` 解码：**119/119 raw 逐字节相等**；总字节 **38,596,730** = rate `cache256_no17` 合计；逐项=rate 119/119；payload_bits 与实现者 119/119、stream SHA 与实现者 119/119。此流是合法 0x24，但编码器策略不等于规范 canonical 策略，**不期望本复核 canonical reencode 与其逐字节相同**（未做该比较；长度/SHA/解码已独立核对）。

## 5. 负向与边界验证

源码：[neg11.py](neg11.py)；结果：[negative_tests.csv](negative_tests.csv)、[negative_summary.json](negative_summary.json)。每条 crafted 用例同时交给本复核独立解码器与实现者解码器；其中旧 decoder 检查交给按原 container10 源码编译的 `legacy_qnc2_tool`。

### 5.1 crafted 用例（146/146 全部符合预期）

|类别|数量|覆盖/预期（摘要）|
|---|---:|---|
|qnc2_flags|71|RGBA b6/b8/b10：非法 flags → ERR_FLAGS（含 0x0C/0x14/0x34/0x3C/0x1D/0x25/0x2D/0x40/0x44/0x80/0x84/0xFF/0x3F）；合法非 RGBA（0x00/0x01/0x05/0x0D/0x15）→ ERR_UNSUPPORTED；explicit expect=base 不匹配 → ERR_FLAGS；YUVA 0x15 非法 flags → ERR_FLAGS、合法非 YUVA（0x00/0x01/0x04）→ ERR_UNSUPPORTED|
|old_decoder_reject|4|旧 container10 decoder 对实际 b6/b8/b10/0x15 小流：`parseHeader: ERR_FLAGS`（4/4）|
|cross_profile|2|RGBA decoder 对 0x15 → ERR_UNSUPPORTED；YUVA decoder 对 0x04 → ERR_UNSUPPORTED|
|shell_header|18|最短 ULEB 非规范末 00 → ERR_GRAMMAR；w/h=0 → ERR_DIMENSIONS；>65536 / 第4字节 → ERR_LIMIT；头内截断 → ERR_TRUNCATED；len<4 → ERR_TRUNCATED；旧 magic QNC1/QNA9/QNRG → ERR_LEGACY；未知 magic → ERR_MAGIC（RGBA b8 与 YUVA 0x15 各覆盖）|
|rgba_index2_negative|25|b6/b8/b10：未写非零槽 idx=1、max idx=2^b−1 → ERR_GRAMMAR；b8 0xF0..0xFD 全 14 码 → ERR_GRAMMAR；0x04 的 0xE0/0xE1/0xEF/0xF0/0xFD → ERR_GRAMMAR（旧 profile 不解释新 INDEX2）|
|rgba_index2_positive|3|b6/b8/b10：零初始化槽 idx=0、v=0 合法命中（bucket_b(0)=0），解码得 RGBA=0，raw 相等|
|rgba_vector_positive|5|FORMAT 实向量 v1(b6/b8/b10)、v2(b8)、v3(b8)：hex/SHA 匹配、独立+实现者 decode raw 正确、重编码=给定流|
|yuva_gap8_negative|12|首行 gap8 pred=1 → ERR_PREFIX；首行旧 UP GH → ERR_PREFIX；gap8 gamma 17 个前导 0 → ERR_RUN；gap8 非零 8bit 字段=0 → ERR_GRAMMAR；完整块 gamma(18)→g=17>16 → ERR_RUN；短尾 n=8 gamma(10)→g=9>8 → ERR_RUN；旧 tag14 4 个 0 后 u=2<4 → ERR_GRAMMAR；短尾 tag15 ext0 RUN → ERR_RUN；RUN count=2>1 → ERR_RUN；REPEAT_RUN y=0 → ERR_PREFIX；CONST_RUN gamma overlong → ERR_RUN；CONST_RUN n=2>1 → ERR_RUN|
|legacy_gap8_interop|3|flags 0x0D W=16,H=2：首行 GH tag0 后第二行 tag15 ext1 inner15 → ERR_GRAMMAR（旧嵌套）；0x0D 首行 tag15 ext1 → ERR_PREFIX（旧先判首行）；把 0x15 gap8 流仅改 flags=0x0D+重算 CRC → ERR_PREFIX|
|yuva_gap8_positive|3|FORMAT §5 最小例 W=16,H=1 Y=[100,0×15],U/V/A=0：**69 payload bits / 20 B**，gap8_blocks=1/gap8_left=1/nz=2/const_runs=3，独立+实现者 OK raw 相等；FORMAT §5 末尾非零例（Y=[0×15,5]）**61 payload bits / 19 B**，nz=1，无额外结束符即正确；合法非最短 gap8 全零块（Y gamma(17)，16 个零）**53 payload bits / 18 B**，gap8_blocks=1/nz=0，双向接受（编码器不会发）|

所有 146 crafted 行均 `pass_ind=1, pass_impl=1, pass_old=1`；`failed_cases=[]`。旧 decoder 只有上述 4 条 exp_old 非空的断言，其余 142 条的 pass_old 仅表示不适用。

### 5.2 实际流 sweep（truncate/CRC/trailing；双向）

|对象|变异|条数|期望|独立 decoder bad|实现者 decoder bad|
|---|---|---:|---|---:|---:|
|RGBA base+b6+b8+b10 全部 476 流|去掉末尾 1 字节|476|ERR_TRUNCATED|0|0|
|同上|末字节（CRC）翻 1 bit|476|ERR_CRC|0|0|
|同上|末尾追加 1 个 0x00|476|ERR_TRAILING|0|0|
|YUVA 0x15 全部 119 流|去掉末尾 1 字节|119|ERR_TRUNCATED|0|0|
|同上|末字节（CRC）翻 1 bit|119|ERR_CRC|0|0|
|同上|末尾追加 1 个 0x00|119|ERR_TRAILING|0|0|

合计 1785 个实际流变异、3570 次解码观察，0 bad。

### 5.3 padding（实际流末字节未用高位）

按 profile 抽样实际流：RGBA base/b6/b8/b10 各取最小+最大 pad_bits>0 流（8 例），YUVA 取最小2+最大2（4 例），共 **12 例**。把末载荷字节的最低未用位翻 1：不重算 CRC 与重算 CRC 两种变异，独立 decoder 与实现者 decoder 均 **ERR_PADDING**（12×4=48 次观察全部），印证 FORMAT 的 PADDING 检查先于 CRC。

### 5.4 合成正例、编码器交叉

[negative_summary.json](negative_summary.json) `synthetic_positive` 11 例全部 `encoders_byte_equal=1, decode_raw_equal_ind=1, decode_raw_equal_impl=1`：
- RGBA b6/b8/b10：透明隐藏 RGB W=1、W=2（RGBA=(12,34,56,0) 重复，短尾 same 状态）；非平坦 W=10（含透明+部分透明，40 像素组+短尾）。本复核 encoder 与实现者 encoder 输出逐字节相等，双向解码 raw 相等。
- YUVA 0x15：最小 gap8 例（20 B）；混合 W=17,H=2（带短尾、UP/LEFT、行/四平面）49 B；编码器互等、双向回环。

补充手工检查：FORMAT v3 的 raw 列表中“65”是十进制（0x41；`rgba11/FORMAT` 写成 `(00 00 00 65)` 未加 0x，易被误读为 hex 0x65；给定流解码出 `00 00 00 41`、SHA 与文档一致，本复核按 0x41 修正自己的测试字面值后 raw/SHA 均通过）。这是**文档记法歧义，不是实现/流差异**。

## 6. prefix11 交叉核对（明确：非独立重跑）

结果：[prefix11_crosscheck.json](prefix11_crosscheck.json)、[prefix11_crosscheck.csv](prefix11_crosscheck.csv)。**范围声明：prefix11 的 DeferredRowEncoder 未由 verify11 独立实现或重跑；读取计数器、内存峰值和 sizeof 是实现者 CSV/编译器探针的声明。本复核只做其 CSV/JSON 自洽重算、报告口径核对，以及用独立实际流 SHA/bytes 核对 `gap8_actual_sha.csv`。**

- 21 项交叉检查全部 match。有效 CSV 行 **12,438**（selftest 2068 + boundary 8778 + matrix_yuv9 640 + matrix_yuva10 952）；这些行 `bytes_equal=1, decode_eq=1`，且声明 `external_reads == raw_bytes`（逐行自洽，0 例外；注意这是实现者报告的计数，**不是独立观测**）。
- 从 prefix11 CSV 重算 maxima：`stage_bytes_peak=4607`（≤4608；cap 4608）、`stage_bits_peak=36855`（≤36864）、`group_bytes_peak=16`、`stage_data_peak=4623`；boundary 中 `stage_bytes_peak==4607` 行数 42。与其 `summary.json` 的声明一致（all_pass=true，57 checks）。
- **独立对上**：`gap8_actual_sha.csv` 119 行的 `sha256_actual` 与本复核从 `build-yuva11/streams/<id>.qnc2` 独立计算的 SHA **119/119** 相等；`bytes` 119/119 相等。
- aggregate 重算：从 matrix CSV 按 profile/variant=stage 求和与 `aggregates.csv` 一致：QNC2_0x15 **21,851,087**（=本复核独立实际流总量），QNC2_0x0D **22,324,999**（=rate yuva/round10 实际），QNC2_0x05 22,331,220，YUVA10_FLAGS7 22,333,567，YUV9_FLAGS7 618,928,187。前两者另有独立/已发布总量印证，后三者仅 prefix 内部矩阵与 aggregate 自洽。
- `sizeof.csv`（例如 DeferredRowEncoder 536 B、Workspace 48 B）仅转述实现者编译探针；verify11 未重测。stage 4608/4607 的构造上限含义属 prefix11 REPORT/DESIGN；本复核只确认其 CSV maxima 与摘要声明一致。

## 7. 差异、未确认与未完成

**差异：0 个实现偏差。** 在 oracle、476 条 RGBA 流、119 条 YUVA 流、146 个 crafted 负向/边界、1785 个实际流变异、12 个 padding 抽样、11 个合成正例和上游重建 SHA 上，没有发现与 FORMAT/rate.csv/实现者公布 CSV 不一致的实现结果。

**标签/口径备注（非代码差异）**：
1. REVIEW 把新74 QOY3 标为估算。本复核用原版 `qoy.h` 实际编码 119 条验证，新74 74/74 与估算值完全相等；可以在后续文字中改为实际测量（本复核未改 `review-rate10` 旧文档）。
2. `rgba11/FORMAT.md` v3 raw 记法未标 0x；按十进制 65(=0x41) 解码/重编码/ SHA 均自洽。
3. `rate.csv` 的 `all_packed/all_hybrid/A_packed/A_hybrid`、`rehash64`、`cache256linear` 仍是**估算列**，无实际流语法/实际流；`all_gap8`、`cache64/cache256/cache1024` 与 `qoy4/qoy3/yuva/qoi4/rgba` 已有实际流/上游实际长度对账。`cache256_no17` 有实现者的策略消融实际流（本复核只独立解码，非正式 profile）。

**未确认/未完成（不得当作已证）**：
- prefix11 的读取计数/阶段峰值/sizeof 未由 verify11 独立运行或独立测量；只做 CSV/摘要/源码声明交叉与 independent actual-SHA 对拍。
- I420 未重新做新解码；按任务/lead 要求不重复上轮有 bug 的新 I420 解码，复用第九轮全量证据 + mem10 旁证；本轮 0x15 只涉及 YUVA420P，未推断 I420。
- 未做性能、RSS、SIMD、CUDA 结论；未做产线/最终 Alpha 载荷冻结判断。
- 新 74（含本轮）仍是设计集复用；没有新留出泛化结论。
- 本复核没有独立实现 prefix11 的增量编码器，也未重新运行实现者 prefix11 编码器来做读取/内存计数；因此 prefix11 的 4607/4623 等数字仅作为“实现者声明经 CSV 自洽核对”。

## 8. 复跑（WSL Arch Linux，g++ 16.2.1 / Python 3.14；编译/实际流/临时均在 ignored build）

```bash
# oracle
python research/qoi-next/round11-verify/make_manifest.py bin/qoi-next-research/round11-verify/items.tsv
g++ -O2 -std=c++17 -o bin/qoi-next-research/round11-verify/oracle11 research/qoi-next/round11-verify/oracle11.cpp
bin/qoi-next-research/round11-verify/oracle11 bin/qoi-next-research/round11-verify/items.tsv bin/qoi-next-research/round11-verify/oracle11.csv
python research/qoi-next/round11-verify/check_oracle.py
# 上游重建
gcc -O2 -I. -o bin/qoi-next-research/round11-verify/qoy_actual research/qoi-next/round11-verify/qoy_actual.c
gcc -O2 -I. -o bin/qoi-next-research/round11-verify/qoi_recon research/qoi-next/round11-verify/qoi_recon.c
bin/qoi-next-research/round11-verify/qoy_actual bin/qoi-next-research/round11-verify/items.tsv bin/qoi-next-research/round11-verify/qoy_actual.csv bin/qoi-next-research/round11-verify/recon
bin/qoi-next-research/round11-verify/qoi_recon bin/qoi-next-research/round11-verify/items.tsv bin/qoi-next-research/round11-verify/qoi_recon.csv bin/qoi-next-research/round11-verify/recon/qoi
python research/qoi-next/round11-verify/check_upstream_recon.py
# 实际流独立 codec + 分析
g++ -O2 -std=c++17 -o bin/qoi-next-research/round11-verify/rgba11_indep research/qoi-next/round11-verify/rgba11_indep.cpp
g++ -O2 -std=c++17 -o bin/qoi-next-research/round11-verify/yuva11_indep research/qoi-next/round11-verify/yuva11_indep.cpp
bin/qoi-next-research/round11-verify/rgba11_indep batch bin/qoi-next-research/round11-verify/items.tsv bin/qoi-next-research/build-rgba11/streams bin/qoi-next-research/round11-verify/rgba11_batch.csv
bin/qoi-next-research/round11-verify/yuva11_indep batch bin/qoi-next-research/round11-verify/items.tsv bin/qoi-next-research/build-yuva11/streams bin/qoi-next-research/round11-verify/yuva11_batch.csv
python research/qoi-next/round11-verify/analyze_rgba11.py
python research/qoi-next/round11-verify/analyze_yuva11.py
python research/qoi-next/round11-verify/check_no17.py
# 负向 / prefix 交叉
g++ -O2 -std=c++17 -o bin/qoi-next-research/round11-verify/legacy_qnc2_tool research/qoi-next/container10/qnc2_tool.cpp
python3 research/qoi-next/round11-verify/neg11.py
python research/qoi-next/round11-verify/check_prefix11.py
```

## 9. 交付物清单

源码/脚本：[oracle11.cpp](oracle11.cpp)、[qoy_actual.c](qoy_actual.c)、[qoi_recon.c](qoi_recon.c)、[rgba11_indep.cpp](rgba11_indep.cpp)、[yuva11_indep.cpp](yuva11_indep.cpp)、[make_manifest.py](make_manifest.py)、[check_oracle.py](check_oracle.py)、[check_qoy_actual.py](check_qoy_actual.py)、[check_upstream_recon.py](check_upstream_recon.py)、[analyze_rgba11.py](analyze_rgba11.py)、[analyze_yuva11.py](analyze_yuva11.py)、[check_no17.py](check_no17.py)、[neg11.py](neg11.py)、[check_prefix11.py](check_prefix11.py)。

CSV/JSON：[oracle11_recomputed.csv](oracle11_recomputed.csv)、[oracle_check.json](oracle_check.json)、[qoy_actual_check.json](qoy_actual_check.json)、[upstream_reconstruction.json](upstream_reconstruction.json)、[rgba11_verification.csv](rgba11_verification.csv)、[rgba11_summary.json](rgba11_summary.json)、[rgba11_no17_ablation.json](rgba11_no17_ablation.json)、[yuva11_verification.csv](yuva11_verification.csv)、[yuva11_summary.json](yuva11_summary.json)、[negative_tests.csv](negative_tests.csv)、[negative_summary.json](negative_summary.json)、[prefix11_crosscheck.csv](prefix11_crosscheck.csv)、[prefix11_crosscheck.json](prefix11_crosscheck.json)。

本报告所有“实际”均指实际码流/实际编译结果；“估算”列均已单独标注。未修改实现者/旧目录、未 stage/commit。
