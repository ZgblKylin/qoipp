# 第七轮 W8 / GW8 压缩率与码流独立复核（task-34）

**复核结论：用户 `review-rate6/sizes.csv` 的 W8/GW8 位长与字节数估算全部成立；rate8-codec 最终交付的 392 条 W8/GW8 实际码流全部可以独立解码回原始样本，且与本次独立参考编码器逐字节一致。未发现会改变压缩率结论的漏算、低估或高估。**

- 估算重算：196/196 条流与 `sizes.csv` 的 **全部 11 个重算列**逐项数值相等（`checks.json`）。
- 实测码流：392/392 条（196 W8 + 196 GW8）通过 header、CRC32、补零、payload_bits、字节数、独立解码逐字节 raw 比对；392/392 条与独立编码器逐字节相等；392/392 条码流 SHA256 与 codec 最终清单一致。
- 实际字节与胜负：W8 总字节 **701,416,601**，GW8 **653,792,673**，上游 ref **712,547,186**；W8 对上游严格小/等/大 = **133 / 0 / 63**，GW8 = **157 / 0 / 39**。
- 边界与错误：752 个独立边界往返用例全部通过；47 个损坏流/错误路径/容量用例全部通过。
- 独立重编码上游 QOI/QOY：196/196 条 `ref` 字节数复现，196/196 条参考编码往返无损。

原始数据仅从 ignored `bin/qoi-next-research/data/round6/raw` 只读；码流从 ignored `bin/qoi-next-research/build-rate8/streams` 只读；本任务只写 `research/qoi-next/rate8-verify/`，构建临时文件只在 WSL `/tmp`。未执行任何 git add/commit/stage。本次不测性能，也未为吞吐绑核。

## 1. 输入与口径

- 数据集：round6 realset，118 个 item、196 个 item×layout 流。布局计数：RGB24 48、I420 118、NV12 30。
- 30 条 NV12 是同一内容 I420 的交错 UV 复核副本，不能当成 30 条独立内容；排除 NV12 后为 166 个非重复内容/颜色模型流。
- 70 条车载 I420 来自 7 个相机各 10 帧，是同一采集片段；`*_alpha_diag` 是扁平化诊断输入（RGB24/I420/NV12），**不是 RGBA/YUVA 无损结果**。
- 上游对照：RGB24 对原版 QOI；I420/NV12 对原版 QOY，均为完整码流字节（含 14 B 头 + 8 B 尾标记/EOF）。
- `pixels` 为 width×height；候选 bytes 含 32 B 帧头，payload 位流跨行、跨平面连续，帧末只补零一次；bpp=8×完整字节/pixels。

## 2. 独立实现与验证方法

### 2.1 位长估算重算（不使用 probe.ps1 或 codec 代码）

`rate8_verify.cpp` 按 REVIEW/probe 的规则描述重新实现：逐平面逐行 LEFT（行首 prev=0）、模 256 有符号 8 bit 残差、ZigZag；每个完整 8 样本块 3-bit 标签 + w×8 bit 载荷（w∈{0,2,3,4,5,6,7,8}）；每行尾部不足 8 的 remainder 按 8 bit raw；短组（宽 mod 8 / 16 组规则）逐字节核算；GW8 在 RGB24 上先做 `(R−G,G,B−G) mod 256` 可逆变换，YUV 上 GW8 等同 W8。共输出 11 个估算列：`base,noTags,full,W16,H16,W8,H8,GW16,GH16,GW8,GH8`，并保留未取整的 `bits_W8 / bits_GW8` 与补零位数。

`run_estimate.py` 从 `all_streams.csv` 与 196 个 raw 建立 manifest（校验 raw 文件长度 = 理论大小），驱动 `rate8_verify estimate`，再与用户 `review-rate6/sizes.csv` 按 item×layout 全量对账，生成 `own_estimate.csv`、`sizes_column_compare.csv`、`recount_streams.csv`、`bucket_summary.csv`、`checks.json`。

### 2.2 实际码流独立编解码（只依据 FORMAT.md）

`rate8_independent.hpp` 是独立编写的 W8/GW8 编码器与严格解码器；`rate8_stream_verify.cpp` 对 codec 的 392 条真实 `.qn8` 文件执行：

1. 按 FORMAT.md 解析 32 B 小端头：magic `QNR8`、version=1、layout、flags（bit0 BLOCK8 必须=1；bit1 GREEN_TRANSFORM 仅 RGB24）、header_bytes=32、width/height、payload_bits、payload_crc32、header_crc32；独立实现 CRC-32/ISO-HDLC 并校验两处 CRC。
2. 校验实际文件长度 = 32 + ceil(payload_bits/8)，最后字节高位补零；确认无 trailing、无截断。
3. 按 LSB-first 位序独立读取：3-bit tag → 位宽映射（`tag=0→w=0`，`tag=1..7→w=2..8`）；块内读 `w` bit 的 ZigZag 残差并还原；行尾 remainder 读 8-bit 变换域样本；逐平面逐行重置 prev=0；最后核对实际消费位数 = payload_bits。
4. 独立反变换并写回 raw（RGB24 GW8 反变换 `(R=(R′+G) mod 256, B=(B′+G) mod 256)`），与 round6 raw **逐字节**比较。
5. 同时用独立编码器从 raw 重新编码，与 codec 实际码流 **逐字节比较**；并核对块数、raw tail 样本数、w=0/2/3/4/5/6/7/8 直方图与 codec `streams.csv` 逐项一致。
6. 用 FORMAT.md §7 的两个手工 41 B 样例做自检：`514e5238…`（RGB24 8×1 W8，65 bits，payload_crc32=0x53AE3BB1，header_crc32=0x42CB9B29）与 `514e5238…`（RGB24 3×1 GW8，72 bits，payload_crc32=0x03882EC9，header_crc32=0xDF93C878）均逐字节匹配，独立解码回原 raw。

> 说明：`rate8_independent.hpp`、`rate8_stream_verify.cpp` 不 include、不链接 codec 的 `qn_rate8.hpp`。只有单独的错误/容量测试 `rate8_api_tests.cpp` 为测试被测实现而调用 codec 公共 API；它不从 codec 取期望字节（期望字节来自本目录独立编码器）。

### 2.3 上游 QOI/QOY 公平性复算

`upstream_ref.cpp` 直接 include 未改动的 `third_party/qoi.h` / `third_party/qoy.h`，按与 realset 相同的口径从 raw 重算：RGB24 以 QOI channels=3 编码；I420/NV12 由本次独立写出的 2×2 YCbCr 块转换（奇数宽高按 QOY 语义边缘重复）后以 QOY `QOY_FORMAT_YCBCR420A` 编码，并做往返验证。输出 `upstream_ref.csv`，与 `sizes.csv.ref`、`screen.json`、`all_streams.alt_bpp` 对账。

## 3. 估算重算结果（196 条）

### 3.1 与用户 `sizes.csv` 对账

`checks.json`：`all_columns_equal = 196`、`sizes_column_mismatch_counts = {}`。11 列逐格数值相同（196×11 = 2156 个单元格）；`W8/GW8` 的未取整 payload bits 也完全一致。估算列单位均为完整字节（32 B 头 + ceil(bits/8)），实际码流字节数的逐字节核验见第 4 节。

### 3.2 分组严格小于上游计数与总字节比

下表为独立重算字节：`候选` 为 W8 或 GW8 的完整字节，`ref` 为该组上游完整字节之和；`比 = 候选合计 / ref 合计`，小于 1 为优于上游。胜负判定逐流用完整字节严格 `<`。

| 分组 | n | W8 小/等/大 | W8 候选合计 | W8 比 | W8 节省 | GW8 小/等/大 | GW8 候选合计 | GW8 比 | GW8 节省 |
|---|---:|---|---:|---:|---:|---|---:|---:|---:|
| 车载 I420 | 70 | 70/0/0 | 198,639,519 | 0.903320 | 9.668% | 70/0/0 | 198,639,519 | 0.903320 | 9.668% |
| 照片 I420 | 16 | 12/0/4 | 73,512,485 | 0.977115 | 2.288% | 12/0/4 | 73,512,485 | 0.977115 | 2.288% |
| 照片 RGB24 | 16 | 2/0/14 | 177,134,025 | 1.089727 | −8.973% | 16/0/0 | 136,589,851 | 0.840299 | 15.970% |
| 游戏 I420 | 16 | 12/0/4 | 43,823,572 | 0.947211 | 5.279% | 12/0/4 | 43,823,572 | 0.947211 | 5.279% |
| 游戏 RGB24 | 16 | 7/0/9 | 100,907,265 | 1.008634 | −0.863% | 11/0/5 | 98,266,998 | 0.982243 | 1.776% |
| 窗口 I420 | 16 | 4/0/12 | 7,231,561 | 1.077468 | −7.747% | 4/0/12 | 7,231,561 | 1.077468 | −7.747% |
| 窗口 RGB24 | 16 | 0/0/16 | 17,246,105 | 1.387713 | −38.771% | 6/0/10 | 12,806,618 | 1.030489 | −3.049% |
| NV12 复核 | 30 | 26/0/4 | 82,922,069 | 0.927375 | 7.262% | 26/0/4 | 82,922,069 | 0.927375 | 7.262% |
| 非重复 166（排除 NV12） | 166 | 107/0/59 | 618,494,532 | 0.992559 | 0.744% | 131/0/35 | 570,870,604 | 0.916132 | 8.387% |
| 全部布局 | 196 | 133/0/63 | 701,416,601 | 0.984379 | 1.562% | 157/0/39 | 653,792,673 | 0.917543 | 8.246% |

各组 ref 合计：车载 I420 219,899,374；照片 I420 75,234,192；照片 RGB24 162,549,034；游戏 I420 46,265,885；游戏 RGB24 100,043,474；窗口 I420 6,711,626；窗口 RGB24 12,427,715；NV12 89,415,886；非重复 166 623,131,300；全部 196 **712,547,186**。

**与 REVIEW 表逐项核对：全部一致。** 特别是：车载 I420 W8=70/70、GW8=70/70；照片 RGB24 W8=2/16、GW8=16/16；非重复 166 W8=107、GW8=131；全部布局 W8=133、GW8=157；NV12 26/30 两条重复口径一致。`checks.json` 中 `expected_matches_observed=true`。

### 3.3 余量与边界观察

- 车载 I420 每帧都更小：最差 `auto_cam02_f05/i420` 仍节省 **5.161%**，最好 `auto_cam06_f08/i420` 节省 **12.721%**（REVIEW 称最差约 5.2%，吻合）。
- 照片 RGB24 加 GW8 后 16/16 全部胜出，逐流节省范围 **12.444%–20.114%**；W8 仅 `photo07`、`photo12` 两条胜出，组总字节反而膨胀 8.973%。
- 全部 196 流中最小的胜出余量是 `win15/i420` 的 **150 B（0.0132%）**；最小的失败差距是 `win11/i420` 的 **7,045 B**。没有相等流。
- 最差失败为 `win12/rgb24`：W8 是 ref 的 4.2019 倍（348,896 vs 83,032 B），GW8 仍是 3.7697 倍（313,005 vs 83,032 B）；窗口 RGB24 组合计 GW8 仍比上游大 3.049%。这与 REVIEW 的「仍有 16 条失败」方向一致（失败集具体拆解见 task-35/qoi-analysis，不在本报告范围）。
- 最大单流节省：W8 `game13/rgb24` 省 1,036,004 B；GW8 `photo11/rgb24` 省 2,885,322 B。

## 4. 392 条实际码流独立校验结果

### 4.1 逐流结果计数（`stream_verify_summary.json`）

| 检查项 | 通过/总数 |
|---|---:|
| 期望流文件存在且清单精确匹配（392 个 `.qn8`，无缺失、无多余） | 392/392 |
| header 字段（magic/version/layout/flags/header_bytes/width/height/payload_bits）与 raw/推断一致 | 392/392 |
| header_crc32 独立复算一致 | 392/392 |
| payload_crc32 独立复算一致 | 392/392 |
| padding：文件长度 = 32+ceil(bits/8)，且末字节高位补零全 0 | 392/392 |
| payload_bits 与独立估算器未取整 bits 完全相等 | 392/392 |
| 与独立参考编码器从 raw 重编码结果逐字节相等 | 392/392 |
| 独立解码实际码流与 raw 逐字节一致（raw mismatch=0） | 392/392 |
| 块数 / raw tail / w 直方图与独立编码器一致 | 392/392 |
| 与 codec `streams.csv` 的 bytes、payload_bits、blocks、raw_tail、8 个 w 直方图、roundtrip 列一致 | 392/392（全部字段） |
| 实际字节数 = `sizes.csv` 的 W8/GW8 列（并与 `own_estimate.csv` 一致） | 392/392 |
| 与 codec `stream_sha256.csv` 的 392 条 bytes+sha256 一致 | 392/392 |
| codec `streams.csv` 的 `w8_roundtrip` / `gw8_roundtrip` 列均为 `exact` | 392/392 |

实际总字节（独立从 .qn8 文件求和）：**W8 701,416,601 B；GW8 653,792,673 B；ref 712,547,186 B**。实际 W8 胜/平/负 **133/0/63**，GW8 **157/0/39**。

说明：`stream_verify_summary.json` 中 `counts.byte_exact` 是早期别名字段，未参与判定；以 `flag_counts` 与 `counts.byte_exact_ok` 为准（均 392）。最终 `pass=true`、`fail_count=0`。

### 4.2 实际码流的格式细节确认

- 全部 392 条流均符合 FORMAT.md：为 W8（flags bit0=1、GW8 在 RGB24 上 bit1=1、YUV 上 bit1=0）；头固定 32 B，magic `QNR8`，version=1，layout 0/1/2 对应 rgb24/i420/nv12；tail 为每行 `width mod 8` 个原始（变换域）8-bit 样本，块为 `floor(width/8)` 个；所有位跨行、跨平面连续，LSB-first；帧末一次补零。
- 196 条 W8 流 + 196 条 GW8 流：YUV 的 148 条 GW8 与对应 W8 **字节/ SHA256 完全相同**（148/148），符合「YUV 不变换」；NV12 30 条与同 item 的 I420 对应 W8/GW8 字节数均相同（30/30），符合 NV12 只是 UV 交错。
- 补零：W8 与 GW8 均为 164 条流末字节边界对齐、32 条流需要 1..7 bit 补零（mod 8 分布：0:164, 1:7, 2:4, 3:8, 4:5, 5:2, 6:1, 7:5）。实际 32 条补零位全 0；字节数已把补零所在整字节计入；无误算。
- 直方图（全部 196 条合计）：W8 blocks=205,498,186，raw_tail=448,140；w0=37,361,586、w2=58,594,731、w3=32,967,894、w4=25,340,272、w5=21,132,990、w6=15,140,875、w7=9,742,785、w8=5,217,053。GW8 blocks=205,498,186，raw_tail=448,140；w0=40,399,602、w2=60,610,672、w3=41,401,482、w4=23,268,896、w5=16,643,321、w6=11,619,820、w7=7,595,620、w8=3,958,773。两组块数/尾样本相同，符合块结构不受变换影响。

### 4.3 边界、错误与容量（`api_tests.csv`）

- **边界往返 752/752 通过**：47 个尺寸（含 1×1、1×7、7×1、8×1、14×3、15×1、17×5、31×2、33×7、63×1、65×3、129×3、255×2、257×5、3841×17、17×3841、4097×3、3×4097 等）× 4 种布局/变换配置（RGB24 W8、RGB24 GW8、I420、NV12）× 4 种图案（全零、斜坡、0/255 交替、伪随机）。每个用例检查：encode 容量查询（out=null 返回所需长度）、out_cap=need−1 返回 `ERR_CAPACITY` 且 out_len=need、精确缓冲编码成功、与独立编码器逐字节相同、独立解码回 raw、codec 解码回 raw、decode raw=null 查询容量、raw_cap=need−1 返回 `ERR_CAPACITY`、raw_cap 足够（精确或更大）成功。
- **错误/API 用例 47/47 通过**：覆盖 `ERR_TRUNCATED`（长度 0/1/3/4/20/31/40、截断 payload）、`ERR_MAGIC`、`ERR_HEADER_CRC`（翻转 width/CRC 字段）、`ERR_VERSION`、`ERR_HEADER_BYTES`、`ERR_LAYOUT`、`ERR_FLAGS`（BLOCK8=0、未知 bit2/bit7、I420 上设 GREEN_TRANSFORM）、`ERR_DIMENSIONS`（宽/高为 0 或 2^24+1）、`ERR_OVERFLOW`（payload_bits=UINT64_MAX）、`ERR_TRAILING`（追加 0/非 0 字节）、`ERR_PAYLOAD_CRC`（翻转 payload 字节或 CRC 字段）、`ERR_PADDING`（置高补零位并重算 CRC）、`ERR_BITS`（payload_bits +1/+7、无 payload 的 0 bit 头、截断到 64 bit 并重算 CRC）、以及 encode 的参数/尺寸/raw size/空指针/短输出容量、decode 的空 stream/null raw/容量查询与不足。校验顺序（magic→header CRC→version/header_bytes→layout/flags→dimensions→overflow→长度→payload CRC→padding→位流）与 FORMAT.md §6 一致。
- 所有期望状态均来自 FORMAT.md 的规范；没有发现 codec 状态码或边界行为与规范不符。

### 4.4 与 codec 最终交付的对账

codec 最终确认版本：`research/qoi-next/rate8/results/streams.csv` 196 行数据，`stream_sha256.csv` 392 行；本次独立验证用该最终版本核对 `streams.csv` 全部相关列一致，`stream_sha256.csv` 392/392 bytes/SHA256 一致（本目录 `verified_stream_sha256.csv` 为独立计算的同内容 hash）。codec 自报 `test_summary.json` 29/29 PASS 属其自身测试，本报告不以其替代上述独立证据。

## 5. 估算规则公平性评估

### 5.1 上游完整头尾与对照口径

- 本次用未改动的 `third_party/qoi.h`、`third_party/qoy.h` 独立重编码全部 196 条流：`upstream_ref.csv` 的 `upstream_bytes` 与 `sizes.csv.ref` **196/196 完全一致**，与 `screen.json` 的 qoi-enc/qoy-enc `stream_bytes` 196/196 一致，196/196 参考编码往返无损；`all_streams.alt_bpp` 仅保留 6 位小数，反算字节与 ref 的差异为六位小数舍入量级（实测最大 0.586 B，不影响胜负判定；逐字节 ref 以 `upstream_ref.csv` 和 `sizes.csv.ref` 为准）。
- 上游 QOI/QOY 的 `ref` 均为完整码流：**14 B 头 + 8 B 尾标记/EOF = 22 B 固定开销**，不是仅算 chunk/payload。QOI 的输入是 RGB24 channels=3（同一像素输入），不含 alpha 扩张；QOY 输入是由同一 I420/NV12 raw 无损构造出的 YCbCr420A 2×2 块序列。
- 候选 W8/GW8 的 32 B 头已完整计入（比上游 22 B 多 10 B），帧末部分字节也向上取整计入。全部 196 条流的胜负余量都**大于 10 B**（最小胜出余量 150 B，最小失败差距 7,045 B），因此仅因 32 B vs 22 B 头差不可能翻转任何一场胜负；若改用 22 B 头也不会新增胜出（`fairness.json.header_sensitivity_22B` 两个模型均为空）。

### 5.2 RGB 变换可逆性与 YUV 布局

- GW8 的 `(R−G, G, B−G) mod 256` 是双射，逆变换 `R=(R′+G) mod 256, B=(B′+G) mod 256`；不引入 alpha/侧表/额外字节。48 条 RGB24 流的独立解码（含 16 条照片、16 条游戏、16 条窗口）均逐字节还原原始 RGB；392 条中含 GW8 的 196 条均无损。非 RGB 的 GW8 与 W8 字节完全相同 148/148，故 GW8 只应在 RGB24 上作为独立候选统计。
- I420 与 NV12 使用完全相同的 Y/U/V 样本集合（仅 UV 内存布局/交错不同）：估算位长、实际 W8/GW8 字节数在 30/30 条 NV12 与其 I420 对应项一致；NV12 的 30 条计为「复核」独立行，不重复计入主结论 166。
- QOY 在奇数宽/高时按格式要求把边界像素/行重复到偶数 W′/H′ 后编码；W8/GW8 的估算/实测直接对原始 w×h（chroma `ceil(w/2)×ceil(h/2)`）编码，没有补边。为检查该项是否造成虚高胜负：23/148 条 YUV 流为奇宽或奇高；本次用**同样的边缘重复偶数几何**重新估算候选 W8/GW8，结果奇几何胜出仍为 13/23，全部布局仍为 W8 133、GW8 157；196 条 YUV 总字节仅增加 11,390 B（W8 合计 701,427,991 B，GW8 653,804,063 B），**无任何胜负翻转**（`fairness_padded.json`、`flips=[]`）。因此「奇数几何下候选少编码被 QOY 补齐的边界样本」这一口径差存在，但不改变任何结论；W8/GW8 原始口径仍按 REVIEW 的 w×h 计算。

### 5.3 估算未规定、但实际格式需要定稿的歧义（均不影响字节数）

1. **w=8 载荷语义**：REVIEW.md / probe.ps1 注释写「8 表示原值 / width 8 means raw」，而 rate8-codec 的 FORMAT.md §5.1/§8 选择「w=8 时写完整 8-bit **ZigZag 残差** `u_k`，不是原始样本值；raw tail 才写变换域样本值」。本次按 FORMAT.md 独立实现后，392 条实际流全部字节相等且可无损解码；**两种语义都占 8 bit/样本，位长与字节数完全相同，不影响估算或胜负**。但若最终格式定稿要保留「8 表示原值」的字面，必须修改实现或修正规范措辞；这不是压缩率差异，也不是当前码流错误。
2. **3-bit 标签码值未由估算定义**：规则只说 3-bit 标签选择位宽集合 `{0,2,3,4,5,6,7,8}`；3 bit 只能编码 8 个码字。FORMAT.md 采用双射 `tag = (w==0 ? 0 : w-1)`（即 tag 0→w0，1→w2，…，7→w8），**8 个码字全部合法、没有保留/非法 tag**。损坏/错误标签不靠非法码字，而靠 header/payload CRC、补零检查和消费位数核对发现。估算只计 3 bit，因此与标签码值无关；实测格式与说明一致。
3. **位序与 32 B 头字段**：probe.ps1 只计算位数，不规定位序、CRC、tag 先/载荷后的具体 bit 顺序，也不规定 32 B 各字段的布局。FORMAT.md 明确为 LSB-first、先 3-bit tag 后块内样本、小端头字段、CRC-32/ISO-HDLC；本次按此独立实现与 codec 全部 392 条逐字节相等，说明该选择自洽且无额外隐藏字节。
4. **短尾规则的 16 样本组 vs 8 样本块写法**：FORMAT.md §5 用每行 `floor(width/8)` 个块 + `width%8` 个 raw 样本；probe.ps1 用 16 样本组。二者在 8 的倍数分组下等价。本次 196 条（含奇宽/奇高，完整列表见 `fairness_streams.csv`）全部实际字节相等，确认无尾部漏算。
5. **补零只发生在帧末一次**：32 条非整字节流已把补零所在字节计入，且实际流高位全 0；不存在每行/每块补零造成的漏算或高估。

### 5.4 局限与未覆盖项

- 仅 round6 196 条流（118 item）；「独立留出集」不在本次复核范围（task-36 holdout 仍在另路工作），不能把本报告当作独立留出验证。
- 只有 W8/GW8 有实际码流并被本报告实测确认；`sizes.csv` 的 base/noTags/full/H16/GH16/Rice 等列虽与本独立估算 11/11 一致，**未产出对应实际码流，也未由本报告实测解码**，它们仍属估算/探索项。
- 未覆盖 RGBA32/YUVA420P 等 alpha 无损；round6 `*_alpha_diag` 仅为扁平化 RGB24/I420/NV12 诊断。
- 未测编码/解码吞吐、内存带宽、SIMD、延迟与绑核性能；本次仅压缩率/格式/正确性。候选码流目前是标量参考实现；不能从本报告推断速度或工程可用性。
- 数据集限制：70 条 auto 为 7 相机×10 帧同片段；30 条 NV12 是 30 条 I420 的交错副本；16 条照片、16 条游戏、16 条窗口含 3/3/9 条 alpha_diag 扁平化项；结论只适用于这 196 条流，不外推到真实 RGBA、视频全量或更多来源。
- 本报告的「上游」指仓库 `third_party/qoi.h`/`qoy.h` 参考实现，不是速度最优或未来版本的 QOI/QOY；QOY 对奇数尺寸的补边口径已在 5.2 单独量化。

## 6. 实测确认 / 未确认清单

### 6.1 已实测确认

- [x] 独立重算 W8/GW8 位长并核对 `sizes.csv`：196/196 全 11 列、2156 个单元格全部相等（§3.1、`checks.json`）。
- [x] 用户表 grep：auto I420 70/70（W8、GW8）；photo RGB24 W8 2/16、GW8 16/16；非重复 166 W8 107、GW8 131；全部 196 W8 133、GW8 157；NV12 26/30（§3.2、`bucket_summary.csv`）。
- [x] 196 条 W8 + 196 条 GW8 实际码流：header/CRC/padding/位序/tail/字节数 392/392；独立解码 raw 逐字节 392/392；独立参考编码 byte-exact 392/392（§4、`verify_streams.csv`、`stream_verify_summary.json`）。
- [x] 实际总字节 W8 701,416,601 B、GW8 653,792,673 B、ref 712,547,186 B；实际 133/0/63 与 157/0/39（§4.1）。
- [x] codec `streams.csv` 统计列 392/392 一致，`stream_sha256.csv` 392/392 一致（§4.1、§4.4）。
- [x] 752/752 边界往返与容量用例、47/47 错误/API 用例通过（§4.3、`api_tests.csv`）。
- [x] 上游 QOI/QOY 用原版库独立重编码 196/196 与 `ref` 一致、往返 196/196；完整头尾 22 B；候选 32 B 头多计 10 B 且不翻转胜负（§5.1）。
- [x] RGB GW8 变换可逆（48 条 RGB 流独立解码还原）、YUV GW8=W8 字节相同 148/148、NV12 与 I420 字节相同 30/30；奇数尺寸补边等口径敏感性不改变任何胜负（§5.2）。

### 6.2 未确认或待定

- [ ] w=8 载荷「原值」还是「完整 ZigZag 残差」的规范措辞与最终语义尚未由用户/最终规范定稿；当前 FORMAT.md 用 ZigZag 残差，实测码流无误，估算无差异（§5.3-1）。
- [ ] 3-bit 标签码值映射、LSB-first、32 B 头具体字段/CRC 非估算规则强制，由 FORMAT.md 选择；对最终格式是否为正式约定待定（§5.3-2/3）。
- [ ] GH16/GH16+连续零块/Rice/GH16 其他列与 base/noTags/full/H16 等只有估算对账，无真实码流/解码验收（§5.4、task-37 方向）。
- [ ] 独立留出集（holdout）、alpha 四通道/YUVA420P 无损、更多相机/游戏/窗口/照片未由本 report 覆盖（§5.4、§1）。
- [ ] 速度/吞吐/内存/并行/SIMD/延迟未确认（用户本轮要求暂缓纯性能优化，本任务未测）。
- [ ] codec 自报 29/29 自测与 bench 未由本报告逐条复跑；本报告只把其作为参考，不把它计入本目录独立通过计数。

## 7. 复跑

WSL 中在 worktree 根目录执行（需要 `bin/qoi-next-research/data/round6/raw`、codec 最终 `bin/qoi-next-research/build-rate8/streams` 与 `research/qoi-next/rate8/results/{streams,stream_sha256}.csv` 已存在；本目录脚本只读它们）：

```bash
bash research/qoi-next/rate8-verify/run_all.sh
```

`run_all.sh` 依次：用 `g++ -O2 -std=c++17` 编译 `rate8_verify.cpp`、`rate8_stream_verify.cpp`、`upstream_ref.cpp`（`-fpermissive -w -I third_party`，因第三方 QOY 为 C 代码）、`rate8_api_tests.cpp` 到 `${RATE8_VERIFY_BIN:-/tmp/rate8-verify-bin}`；运行 `run_estimate.py` → `run_upstream_ref.py` → `analyze_fairness.py` → `analyze_padded.py` → `run_stream_verify.py` → `rate8_api_tests` → `summarize_metrics.py`。本次实际使用 WSL Linux g++ 16.2.1、Python 3.14.10；未改动 codec、raw 或仓库其它目录。

单独复跑（在 WSL 根目录，`$BIN=/tmp/rate8-verify-bin`）：

```bash
g++ -O2 -std=c++17 research/qoi-next/rate8-verify/rate8_verify.cpp -o /tmp/rate8-verify-bin/rate8_verify
RATE8_VERIFY_TOOL=/tmp/rate8-verify-bin/rate8_verify python3 research/qoi-next/rate8-verify/run_estimate.py
g++ -O2 -std=c++17 -I. research/qoi-next/rate8-verify/rate8_stream_verify.cpp -o /tmp/rate8-verify-bin/rate8_stream_verify
RATE8_VERIFY_TOOL2=/tmp/rate8-verify-bin/rate8_stream_verify python3 research/qoi-next/rate8-verify/run_stream_verify.py
g++ -O2 -std=c++17 -I. research/qoi-next/rate8-verify/rate8_api_tests.cpp -o /tmp/rate8-verify-bin/rate8_api_tests
/tmp/rate8-verify-bin/rate8_api_tests research/qoi-next/rate8-verify/api_tests.csv
```

## 8. 本目录文件索引

- 源码：`rate8_verify.cpp`（独立估算器）、`rate8_independent.hpp`（独立 W8/GW8 参考编解码器）、`rate8_stream_verify.cpp`（392 流校验驱动）、`rate8_api_tests.cpp`（边界/错误/容量驱动）、`upstream_ref.cpp`（原版 QOI/QOY 重编码）。
- 复跑脚本：`run_all.sh`、`run_estimate.py`、`run_upstream_ref.py`、`analyze_fairness.py`、`analyze_padded.py`、`run_stream_verify.py`、`summarize_metrics.py`。
- 估算输出：`own_estimate.csv`（196 行，11 列估算 + bits）、`sizes_column_compare.csv`（196 行×11 列对账）、`checks.json`、`recount_streams.csv`（逐流候选/ref/胜负/补零）、`bucket_summary.csv`、`metrics_for_report.json`。
- 公平性输出：`upstream_ref.csv`、`fairness_streams.csv`、`fairness.json`、`padded_candidate.csv`、`fairness_padded.json`。
- 实测输出：`verify_streams.csv`（392 行逐流校验明细）、`stream_verify_summary.json`、`verified_stream_sha256.csv`（392 条独立 SHA256）、`api_tests.csv`（799 条用例记录：752 边界 + 47 错误/API）。

---

*本报告中文，仅用于第七轮 W8/GW8 压缩率专项验证；不是 QOI Next 格式定稿规范，也不包含纯性能优化结论。*
