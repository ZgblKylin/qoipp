# QOI Next 第七轮：W8/GW8 完整编解码器与 196 流实测

## 1 尺寸硬约束结论

**尺寸硬约束：全部 196 条布局流未通过。** W8 严格小于、等于、大于上游参考的条数为 **133 / 0 / 63**；GW8 为 **157 / 0 / 39**。W8 有 63 条、GW8 有 39 条流没有严格小于 QOI/QOY。

按「每条流都须严格小于上游」的口径，只有以下内容 profile 全部过门：

- **车载 I420（W8、GW8 相同）**：70/70 条严格更小，总字节比 0.9033，中位 0.8936，最小–最大 0.8728–0.9484；最差一条也小约 5.2%。
- **车载 NV12（W8、GW8 相同）**：14/14 条严格更小，总字节比 0.9061。
- **照片 RGB24（仅 GW8）**：16/16 条严格更小，总字节比 0.8403，中位 0.8413，最小–最大 0.7989–0.8756。照片 RGB24 的 W8（无绿色差分）只有 2/16 条更小，总字节比 1.0897，未过门。

其余分组都不满足全胜：照片 I420 12/16、游戏 I420 12/16、游戏 RGB24（W8 7/16，GW8 11/16）、窗口 I420 4/16、窗口 RGB24（W8 0/16，GW8 6/16）。不重复计 NV12 的 166 条为 W8 107/166、GW8 131/166。全部 30 条 NV12 复核为 26/30。

全量口径（196 条布局流，含重复 NV12）：

| profile | 总字节 | 对 ref 总字节比 | 节省字节 | 中位比 | 最小比 | 最大比 | < / = / > |
|---|---:|---:|---:|---:|---:|---:|---|
| W8 | 701,416,601 | 0.9844 | 11,130,585（−1.56%） | 0.9421 | 0.8728 | 4.2019 | 133 / 0 / 63 |
| GW8 | 653,792,673 | 0.9175 | 58,754,513（−8.25%） | 0.9150 | 0.7989 | 3.7697 | 157 / 0 / 39 |
| 上游 ref | 712,547,186 | 1.0000 | — | — | — | — | — |

W8 最小比在 `auto_cam06_f08/i420`，最大比在 `win12/rgb24`；GW8 最小比在 `photo01/rgb24`，最大比同样在 `win12/rgb24`。逐流明细见 [results/streams.csv](results/streams.csv)。

## 2 逐类结果（实测完整码流字节）

口径：同输入、同布局的**完整码流字节数**对比上游原版 QOI（RGB24）或 QOY 三通道（I420/NV12），双方都含各自头尾。比值 = 候选字节 / 上游字节，小于 1 即严格更小。「估算确认」表示该组总数与 `<` 条数是否与用户 `review-rate6` 的估算表一致。

| 分组 | 总数 | W8 < / = / > | W8 总字节比 | W8 中位 | W8 最小–最大 | GW8 < / = / > | GW8 总字节比 | GW8 中位 | GW8 最小–最大 | 估算确认 |
|---|---:|---|---:|---:|---|---:|---:|---:|---|---|
| 车载 I420 | 70 | 70 / 0 / 0 | 0.9033 | 0.8936 | 0.8728–0.9484 | 70 / 0 / 0 | 0.9033 | 0.8936 | 0.8728–0.9484 | 是 |
| 照片 I420 | 16 | 12 / 0 / 4 | 0.9771 | 0.9778 | 0.9531–1.0347 | 12 / 0 / 4 | 0.9771 | 0.9778 | 0.9531–1.0347 | 是 |
| 照片 RGB24 | 16 | 2 / 0 / 14 | 1.0897 | 1.0679 | 0.9108–1.1871 | 16 / 0 / 0 | 0.8403 | 0.8413 | 0.7989–0.8756 | 是 |
| 游戏 I420 | 16 | 12 / 0 / 4 | 0.9472 | 0.9613 | 0.8765–1.1905 | 12 / 0 / 4 | 0.9472 | 0.9613 | 0.8765–1.1905 | 是 |
| 游戏 RGB24 | 16 | 7 / 0 / 9 | 1.0086 | 1.0298 | 0.9046–1.4785 | 11 / 0 / 5 | 0.9822 | 0.9588 | 0.8731–1.4023 | 是 |
| 窗口 I420 | 16 | 4 / 0 / 12 | 1.0775 | 1.3296 | 0.8990–2.4639 | 4 / 0 / 12 | 1.0775 | 1.3296 | 0.8990–2.4639 | 是 |
| 窗口 RGB24 | 16 | 0 / 0 / 16 | 1.3877 | 1.9256 | 1.0750–4.2019 | 6 / 0 / 10 | 1.0305 | 1.2369 | 0.8075–3.7697 | 是 |
| 不重复计 NV12 | 166 | 107 / 0 / 59 | 0.9926 | 0.9440 | 0.8728–4.2019 | 131 / 0 / 35 | 0.9161 | 0.9150 | 0.7989–3.7697 | 是 |
| NV12 复核 | 30 | 26 / 0 / 4 | 0.9274 | 0.9146 | 0.8738–1.1905 | 26 / 0 / 4 | 0.9274 | 0.9146 | 0.8738–1.1905 | 是 |
| 全部布局 | 196 | 133 / 0 / 63 | 0.9844 | 0.9421 | 0.8728–4.2019 | 157 / 0 / 39 | 0.9175 | 0.9150 | 0.7989–3.7697 | 是 |

用户估算表的 10 组 `总数 / W8 / GW8` 全部复现（`summary.json` 的 `review_table_confirmed_all_groups = true`），包括 auto 70/70、photo RGB24 GW8 16/16、全部 133/157。逐 bucket × layout 的表见 [results/summary_buckets.csv](results/summary_buckets.csv) 与 [results/summary_tables.md](results/summary_tables.md)。

## 3 对账、无损与独立复核

196 条 round6 raw 全部参与 W8 与 GW8 两次完整编码（共 392 条流）与两次完整解码：

| 检查 | 结果 |
|---|---|
| W8 实际字节 == `sizes.csv` 的 `W8` 列 | 196 / 196 |
| GW8 实际字节 == `sizes.csv` 的 `GW8` 列 | 196 / 196 |
| `streams.csv` 的 est 列 == `sizes.csv` 的 W8/GW8 列 | 196 / 196 |
| `sizes.csv` 的 `base` 列 == realset `all_streams.csv` 的 `bytes_2_4_5`（估算基线与几何编码器字节对账） | 196 / 196 |
| W8 decode == raw（byte-exact） | 196 / 196 |
| GW8 decode == raw（byte-exact） | 196 / 196 |
| encode/decode 统计一致（blocks、raw tail、tag 直方图、payload_bits） | W8 196 / 196，GW8 196 / 196 |
| 位计数自洽（Σ tag 成本 + 8×tail == payload_bits；bytes == 32 + ceil(bits/8)） | 392 条流 0 失败 |
| 上游 ref 与 `realset/results/screen.json` 的 `qoi-enc` / `qoy-enc` `stream_bytes` 精确相等 | 196 / 196 |
| `ref` 与 `all_streams.csv` 的 `alt_bpp` 在 6 位小数舍入容差内（≤5.1e-7 bpp） | 196 / 196 |
| 上游参照实现与布局匹配（RGB24→QOI 48 条，I420/NV12→QOY 148 条） | 196 / 196 |
| 392 条实际码流已写盘并做 SHA-256 清单 | 392 / 392，缺失 0，字节不符 0 |
| YUV 的 GW8 与 W8 字节及 SHA-256 相同 | 148 / 148 |

实际字节合计：W8 701,416,601 B（`sizes.csv` W8 合计同为 701,416,601 B）；GW8 653,792,673 B（`sizes.csv` GW8 合计同为 653,792,673 B）；上游 ref 合计 712,547,186 B。

独立复核工作流 `rate8-verify`（task-34）已完成并全部通过：392/392 条落盘码流与独立参考编码器逐字节相等、独立解码回 raw 逐字节一致、header/CRC/padding 392/392 通过；`streams.csv` 的 bytes/payload_bits/blocks/raw_tail/w0..w8 直方图及 roundtrip 列与独立统计 392/392 一致；`stream_sha256.csv` 392/392 的字节数与 SHA-256 对上；196 条 W8/GW8 实际字节与 `sizes.csv` 全等；752/752 边界与容量用例、47/47 损坏流/API 用例通过。其报告见 `research/qoi-next/rate8-verify/`。

## 4 格式与实现

位精确规范见 [FORMAT.md](FORMAT.md)，标量参考实现见 [qn_rate8.hpp](qn_rate8.hpp)。要点如下：

- 帧头固定 32 B：magic `QNR8`、version 1、layout（RGB24/I420/NV12）、flags（bit0=BLOCK8 固定为 1；bit1=GREEN_TRANSFORM 仅 RGB24 允许）、header_bytes=32、width/height（1..2^24）、payload_bits（u64 LE）、payload_crc32（覆盖载荷字节，标准 CRC-32/ISO-HDLC，与 Python `zlib.crc32` 同值）、header_crc32（覆盖帧头前 28 B）。总字节恒为 `32 + ceil(payload_bits/8)`。
- 载荷是跨行、跨平面连续的 LSB-first 位流。每个平面每行独立 LEFT 预测，行首 `prev=0`；每行 `floor(width/8)` 个 8 样本块后接 `width%8` 个 8-bit raw 样本（等价于 `probe.ps1` 的 16 样本组写法：组内完整 8 块用标签，不足 8 的 remainder 才 raw）。
- 8 样本块：对 ZigZag 后的残差 `u_k∈[0,255]` 取 `m = OR u_k`，位宽 `w = 0 if m=0; 2 if m<4; 3 if m<8; 4 if m<16; 5 if m<32; 6 if m<64; 7 if m<128; else 8`；写 3-bit `tag = 0 if w=0 else w-1`，再按样本写 `u_k` 的低 `w` bit。块成本 `3 + 8w` bit；`w=0` 不写载荷，8 个残差全为 0。
- 设计选择（不改变任何字节数）：`w=8` 的载荷是完整 8-bit ZigZag 残差；raw tail 存（变换域的）样本字节本身；3-bit tag 与位宽集合 `{0,2,3,4,5,6,7,8}` 双射，8 个 tag 值全部合法，没有单独的非法 tag 码，损坏由 `payload_crc32` 与位计数（`ERR_BITS`）检出。
- 规范备注：`review-rate6/REVIEW.md` 字面上把 `w=8` 称作「原值/raw」，本实现的 FORMAT.md 把 `w=8` 载荷定义为完整 8-bit ZigZag 残差；两者同为 8 bit/样本，实测字节数、胜负与无损均不受影响。最终定稿需统一该措辞与载荷语义（`rate8-verify` 已列为待定项）。
- GW8（RGB24）在编码前做可逆变换 `R'=(R-G) mod 256, G'=G, B'=(B-G) mod 256`，解码后恢复 `R=(R'+G) mod 256, B=(B'+G) mod 256`。I420/NV12 不变换，GW8 码流与 W8 逐字节相同（flags bit1=0）。
- 平面顺序：RGB24 为 R、G、B（逐通道逐行 LEFT）；I420 为 Y、U、V（Y `width×height`，U/V `ceil(width/2)×ceil(height/2)`，各自独立行）；NV12 为 Y、U、V（U 在 UV 对的偶字节，V 在奇字节，步长 2）。奇数宽高按 ceil 取色度尺寸，196 条数据含 `2058×833`、`1125×634`、`7641×1142` 等大量非 16 对齐与奇数高度。
- 帧末只做一次补零到字节边界，高位补零必须为 0（否则 `ERR_PADDING`）；`payload_bits` 与解码实际消费位数必须相等（否则 `ERR_BITS`）。

CLI 与工具：`rate8_cli encode|decode|roundtrip|info`；`rate8_measure` 读取 `sizes.csv`、`all_streams.csv` 与 round6 raw 并生成逐流 CSV；`rate8_test` 做边界/错误测试；`rate8_bench` 做标量吞吐基线。

## 5 边界与错误测试

`rate8_test` 共 29 个命名检查，全部 PASS（`results/test_summary.json`、`results/test.log`）：

- 格式常量与映射：CRC-32 已知向量（`123456789` → `0xCBF43926`）、ZigZag 256 个输入一一对应、3-bit tag/位宽映射与 15 个位宽边界。
- 手工样例：FORMAT.md 的两个 41 B 样例（RGB24 8×1 W8、RGB24 3×1 GW8）逐字节相等并成功解码。
- 位宽边界：`w={0,2,3,4,5,6,7,8}` 各构造一个 8 块，核对 `payload_bits = 9+8w`、tag 位置、总字节与往返。
- 穷举小几何：3 种 layout × 宽 1..40 × 高 1..4 × 5 种内容模式（随机、渐变、全零、全 255、稀疏）× RGB24 两种 transform，共 **3,200** 个 encode→decode 往返用例；每条都与测试内独立重算的 `probe.ps1` 同式位计数、blocks、raw tail、tag 直方图和 `32+ceil(bits/8)` 全等，0 失败。
- 跨行/跨平面连续打包：全零帧 `RGB24 8×8` 72 bit、`I420 16×16` 144 bit、`NV12 16×16` 144 bit、`RGB24 9×2` 66 bit，均按连续位流只补一次零；若按行/平面字节对齐会得到不同字节数。
- 中等尺寸：1025×17、2058×9、33×33 等 RGB24/I420/NV12 的随机内容往返与位计数核对。
- 截断：手工样例 1 的 0..40 全部前缀长度 → `ERR_TRUNCATED`；尾随 +1 B / +4 B → `ERR_TRAILING`。
- 损坏检测：magic 4 字节翻转 → `ERR_MAGIC`；帧头前 28 B 逐字节各翻转 1 bit，28/28 被拒；载荷 72/72 个 bit 翻转 → `ERR_PAYLOAD_CRC`；version、header_bytes、layout、flags（含 RGB24 关闭 BLOCK8、未知位、对 YUV 使用 GREEN_TRANSFORM）与非法维度均有独立用例。
- 非零补零：样例 `payload_bits=65` 末字节高 7 位补零，置任一补零位并重算 CRC 后 → `ERR_PADDING`。
- 位计数：声明 +8 bit 并追加零字节（CRC/补零均合法）→ `ERR_BITS`；声明 +1 bit → `ERR_BITS`；声明 64 bit 并截到 40 B → `ERR_BITS`；声明 57 bit → `ERR_BITS`。
- 错 tag：3-bit tag 全部合法（无保留值），把首块 tag 从 1（w=2）改为 7（w=8）并重算 CRC → `ERR_BITS`（位计数不符）；不重算 CRC 的同类改动 → `ERR_PAYLOAD_CRC`。
- 容量与边界：decode 查询 cap=0 → `ERR_CAPACITY` 且返回所需 raw 字节数，cap=need−1 → `ERR_CAPACITY` 且不改写缓冲，cap=need 成功且 canary 16 B 未被改写；encode 同理（cap=0/need−1/need，可查询所需总字节，canary 未被改写）。
- 参数错误：raw 长度不符 → `ERR_RAW_SIZE`；YUV 要求 transform → `ERR_FLAGS`；宽 0 或 >2^24 → `ERR_DIMENSIONS`；layout=3 → `ERR_LAYOUT`；空 raw 指针 / 空 stream 指针 → `ERR_ARG`。
- 其他：重复编码字节相同；帧头字段与两个 CRC 自描述；`expected_raw_size` 公式（含 2058×833 → 2,572,500 B）核对。

## 6 与上游比较的公平性、适用范围与限制

- **上游参照**：`ref` 取自 `realset/results/screen.json` 的原版 QOI（RGB24，`qoi-enc`）或原版 QOY 三通道（I420/NV12，`qoy-enc`）的 `stream_bytes`，含各自完整头尾。候选字节同样包含 32 B 帧头、全部标签、载荷与帧末补零，没有省略任何字节。候选的 32 B 头比 QOI 的 14 B 头更大，口径不偏向候选。
- **估算公平性**：`sizes.csv` 的 base 列与 realset `bytes_2_4_5` 196/196 相等，`alt_bpp` 反推 `ref` 196/196 在舍入容差内，说明估算与实测在同一份完整字节口径上。GW8 的 `(R-G,G,B-G) mod 256` 变换是双射，无需额外字节（flags bit1 已在 32 B 头内），其 48 条 RGB24 流全部往返一致。
- **数据构成**：196 条布局流只对应 166 组内容×颜色模型；30 条 NV12 是 I420 的 UV 交错重复（不重复计时要看 166 条：W8 107/166、GW8 131/166）。70 帧车载数据来自同一段采集的 7 个相机，不是 70 个独立场景。12 项带透明度的窗口与游戏条目是扁平化诊断输入（RGB24/I420/NV12），不是 RGBA/YUVA 无损结果；`game_alpha_diag` / `window_alpha_diag` 的胜负不能外推到 alpha 码流。
- **只验证固定 W8/GW8**：未实现 Rice/H 编码、连续零块、字典、参数预扫描或 SIMD；`w` 完全由每块 `OR u_k` 即时决定。GAP 窗口/游戏的失败原因（QOI/QOY 的 RUN/INDEX 字节级收益等）不在本任务范围，由 qoi-analysis 工作流分析。
- **硬门槛含义**：全量 196 条未通过，不能把 W8/GW8 当作通用替代格式定稿。若采用，只能明确限定到全胜 profile：车载 I420（70/70）、车载 NV12（14/14）、照片 RGB24 + GW8（16/16）；其余内容（窗口、游戏、照片 I420）仍有大量流不小于上游，需要继续压缩算法探索或保留上游格式。
- **速度数据不是门槛**：本轮只做了未优化的标量基线（见 §7），没有与第六轮优化实现或 QOI/QOY 同配置对比，不能据此判断编码/解码竞争力；按用户要求未做 AVX2/NEON/CUDA 等纯性能优化。

## 7 简单标量吞吐基线（非门槛）

环境：WSL2 Linux x86-64，Intel i9-9900K @ 3.60 GHz（16 逻辑核），GCC 16.2.1，`-O2 -std=c++14 -DNDEBUG`；`taskset -c 1` 单线程；预热 2 次、取 7 个样本的 `steady_clock` 中位数；本实现是逐位标量参考实现（编码含按 bit 计数与写出两遍扫描），只用于确认基线可跑。

| case | layout | mode | 宽×高 | bytes | 编码 MP/s | 解码 MP/s |
|---|---|---|---|---:|---:|---:|
| auto_cam00_f00 | i420 | w8 | 3840×2160 | 4,582,319 | 79.69 | 67.30 |
| auto_cam00_f00 | nv12 | w8 | 3840×2160 | 4,582,319 | 80.80 | 69.17 |
| photo00 | rgb24 | w8 | 3840×2160 | 11,431,722 | 35.13 | 26.37 |
| photo00 | rgb24 | gw8 | 3840×2160 | 8,330,919 | 46.69 | 38.48 |
| game00 | rgb24 | gw8 | 3440×1440 | 5,366,171 | 41.67 | 33.32 |
| win00 | i420 | w8 | 2058×833 | 413,337 | 103.50 | 143.71 |
| win00 | rgb24 | gw8 | 2058×833 | 698,661 | 63.74 | 83.30 |

完整字段（含 raw MB/s、median ns）见 [results/bench.csv](results/bench.csv) 与 [results/bench.json](results/bench.json)。

## 8 复现与产物

在 worktree 根目录运行（WSL，默认绑 CPU1）：

```bash
wsl -- bash research/qoi-next/rate8/run_all.sh
```

脚本依次执行 `build.sh`（构建到 `bin/qoi-next-research/build-rate8/`）→ `rate8_test`（29 项，写 `results/test_summary.json`）→ `rate8_measure`（196 条 raw × W8/GW8，写 `results/streams.csv` 与 `bin/qoi-next-research/build-rate8/streams/*.qn8`）→ `summarize.py`（写 `summary.json`、`summary_groups.csv`、`summary_buckets.csv`、`summary_tables.md`、`stream_sha256.csv`）→ `rate8_bench`（`results/bench.csv/.json`）。可用环境变量 `QN_RATE8_SKIP_BUILD/TEST/MEASURE/BENCH` 分步运行；`QN_RATE8_CPU` 可改绑核。输入为 `bin/qoi-next-research/review-rate6/sizes.csv`（权威估算列）、`bin/qoi-next-research/data/round6/raw/` 的 196 条 raw、`research/qoi-next/realset/results/all_streams.csv` 与 `screen.json`。

手工核对可用 CLI，例如：

```bash
bin/qoi-next-research/build-rate8/rate8_cli roundtrip rgb24 2058 833 1 bin/qoi-next-research/data/round6/raw/windows/win00_rgb24.raw
bin/qoi-next-research/build-rate8/rate8_cli info bin/qoi-next-research/build-rate8/streams/win00_rgb24.gw8.qn8
```

| 产物 | 说明 |
|---|---|
| [FORMAT.md](FORMAT.md) | 32 B 帧头、位序、块与短尾、GW8 变换、错误码、两个手工样例 |
| [qn_rate8.hpp](qn_rate8.hpp) | 标量 C++14 编解码器（`encode` / `decode` / `expected_raw_size` / `Stats`） |
| [rate8_cli.cpp](rate8_cli.cpp)、[rate8_measure.cpp](rate8_measure.cpp)、[rate8_test.cpp](rate8_test.cpp)、[rate8_bench.cpp](rate8_bench.cpp) | CLI、196 流实测、测试、吞吐基线 |
| [build.sh](build.sh)、[run_all.sh](run_all.sh)、[summarize.py](summarize.py) | 构建、全流程复现、汇总与来源核对 |
| [results/streams.csv](results/streams.csv) | 196 行逐流：width/height/pixels、ref、est、实际 W8/GW8 字节、对账、< / = / >、payload_bits、blocks、raw_tail、tag 直方图、roundtrip |
| [results/summary.json](results/summary.json) | 汇总、分组、bucket、layout、tag/padding 统计、检查计数 |
| [results/summary_groups.csv](results/summary_groups.csv)、[results/summary_buckets.csv](results/summary_buckets.csv)、[results/summary_tables.md](results/summary_tables.md) | 分组与 bucket 表（报告 §2 的来源） |
| [results/stream_sha256.csv](results/stream_sha256.csv) | 392 条落盘码流的文件名、字节数、SHA-256 |
| [results/test_summary.json](results/test_summary.json)、`results/test.log` | 29 项测试结果 |
| [results/bench.csv](results/bench.csv)、[results/bench.json](results/bench.json)、[results/ENV.txt](results/ENV.txt)、`results/measure.log` | 吞吐基线、环境、实测日志 |
| ignored `bin/qoi-next-research/build-rate8/` | 可执行文件、392 条 `.qn8` 实际码流（约 1.26 GB）、`examples/` 样例 raw/码流与生成脚本 |

独立留出集（task-36）实测复核另见 [rate8_holdout_measure.cpp](rate8_holdout_measure.cpp)、[summarize_holdout.py](summarize_holdout.py)、[run_holdout.sh](run_holdout.sh) 与 `results/holdout_actual.csv`、`results/holdout_summary.json`、`results/holdout_tables.md`、`results/holdout_stream_sha256.csv`；它不重跑 196 主集。

原始 raw 与派生码流只在被 `.gitignore` 的 `bin/` 下；`research/qoi-next/rate8/` 只包含脚本、匿名汇总 CSV/JSON、报告与规范。未执行 git add/commit/stage。

## 9 仍待解决的问题

- 63 条 W8 与 39 条 GW8 流仍不小于上游，集中在窗口（RGB24 W8 0/16、I420 4/16）、游戏（RGB24 W8 7/16）与照片 I420（12/16）。这些内容的字节级差距与上游 RUN/INDEX 贡献由 qoi-analysis 工作流补测，本轮未在报告中归因。
- `GH16`/Rice、连续零块、`H` 编码属于 `rice-estimate` 工作流，本轮未实现，不能把本报告 W8/GW8 数字当作这些方案的上界或下界。独立留出集实测见 §10。
- 速度与指令数只覆盖标量参考实现；AVX2/NEON/CUDA、并行与 SIMD 路径按要求暂缓，未给出与上游的吞吐对比。
- 独立复核 `rate8-verify` 已完成并全部通过，报告见 `research/qoi-next/rate8-verify/`。

## 10 独立留出集（task-36）实测验证

`rate8-holdout` 的 57 项 / 130 条布局流（photo 48、game 48、window 2、screen 32；去重 114 流，排除 16 条 game NV12）用同一标量编解码器实测：

- **全量 130 流未通过**：W8 严格小于、等于、大于上游 = **51 / 0 / 79**，总字节 648,445,322 vs 604,493,681（+7.27%）；GW8 = **74 / 0 / 56**，总字节 581,446,668（−3.81%）。
- 去重 114 流：W8 42 / 0 / 72（605,448,418 vs 559,200,609，+8.27%）；GW8 65 / 0 / 49（538,449,764，−3.71%）。
- 实测与留出集估算**逐流全等**：W8 130/130、GW8 130/130；与上游胜负判定 130/130、130/130；`est_summary.json` 的 all、去重、by_category_all、by_category_layout、by_group、by_group_layout 共 92 个统计块全部一致。`upstream_baseline.csv` 130/130 匹配；raw 文件大小与 SHA-256 130/130 与 ignored `streams.tsv` 一致。
- 无损：W8、GW8 各 130/130 encode→decode byte-exact；encode/decode 统计 130/130 一致；260 条流位计数自洽 0 失败。260 条 `.qn8` 已落盘并列入 `holdout_stream_sha256.csv`（缺失 0、字节不符 0）；73 条 YUV 流的 GW8 与 W8 字节及 SHA-256 相同。
- **按 bucket 关键结果**：photo/rgb24 W8 5/24（+8.48%）、GW8 22/24（−14.43%）；photo/i420 15/24（−1.11%）；game/rgb24 W8 9/16（+0.33%）、GW8 12/16（−1.44%）；game/i420 与 game/nv12 各 9/16（−5.07%）；screen/rgb24 W8 1/16（+53.15%）、GW8 3/16（+28.69%）；screen/i420 3/16（+17.66%）；window/rgb24 W8 0/1（+23.56%）、GW8 1/1（−8.12%）；window/i420 0/1（+1.62%）。
- **对结论的影响**：留出集上 W8 由 round6 的净节省翻为净膨胀（+7.27%），GW8 仍有净节省但胜率与幅度收窄（74/130、−3.81%）；照片 RGB24 的 GW8 由 round6 的 16/16 降为 22/24，不能再说该 profile 全胜。留出集没有 auto 数据，不能声称「车载 70/70」泛化通过；window 仅 1 项、screen 为历史截图、3 项 alpha_varying 游戏流是扁平化诊断，均需在定稿结论中保留限制。round6 的 133/157 不能直接外推；综合两套数据，全量尺寸硬约束仍未通过。
- 明细：`results/holdout_actual.csv`（130 行逐流实际字节、est、上游、胜负、roundtrip、tag 直方图）、`results/holdout_summary.json`、`results/holdout_tables.md`（含 bucket 与分组完整表）、`results/holdout_stream_sha256.csv`（260 条）。复现：`bash research/qoi-next/rate8/run_holdout.sh`（不重跑 196 主集）。
