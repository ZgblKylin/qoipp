# RGBA10（QNA9 v2 RGBA32）第十轮调研报告

## 0. 结论摘要

- **交付**：完整可编码/解码的 C++14 标量参考实现（`qn_rgba10.hpp` 等），在 alpha9 QNA9 v1 RGBA 语法上派生 **QNA9 v2 / RGBA10**：容器 version=2、仅 layout 0；MASK 与短尾中原本需要 40 bit RGBA literal 的位置可改用 **17 bit 单次 hint 颜色表引用**（首字节 0xC0..0xDF）。旧 QNA9 v1 流保持原义，旧/新解码器通过 version 明确互拒。
- **45 项实际流结果**（完整流含 20 B 头 + 12 B 尾，全部实际编码并回环，不是估算）：RGBA10 **30,727,781 B**，原版 QOI RGBA **41,229,854 B**，Δ = **−10,502,073 B**，**45 胜 / 0 平 / 0 负**（严格小于 45/45）。最小余量 **r9a18：余量 103 B（RGBA10 588 B，QOI 691 B）**。
- **与 review-rate9 估算对齐**：估算总字节（`alpha.csv` 的 `rgba_hint17` 列）30,727,781 B；45 项实际字节逐项与估算**完全相同**，最大绝对偏差 0 B，总和偏差 0 B；总字节与目标 30,727,781 B 一致，最小余量项/值一致。
- **自测**：4,624 checks / 0 failures；200 个尺寸×图案矩阵回环、200 项编码器 hint/color/prev 状态对照独立 oracle、覆盖任务要求的冲突/透明/尾/跨行/GW8/COPY_UP/INDEX、截断、CRC、padding、非法码字与版本拒绝。
- **独立进程复核**：落盘的实际候选流 45 条、QOI 实际流 45 条、原始 raw 45 个的 SHA-256/长度均与 `comparison.csv` 一致；`rgba10_tool` 逐项 `decode --expect raw` 45/45 通过，`verify`（重编码等于落盘流、解码等于 raw、stats 一致）45/45 通过。
- **口径**：45 项是 review-rate9 已读过的回归集，不是新留出；本轮没有据此宣称泛化。无性能/SIMD/CUDA 结论，未叠加 22 bit/差分对照，未逐图挑方案。实际流/编译物/外部 raw 只在 ignored `bin/qoi-next-research/build-*`，未 stage/commit。

## 1. 任务、基线与写入范围

- 任务：task-49 / tree `tree-c5b3dc507eab6ee3` / agent `rgba10`；基线 `feat-qoi-next` ac9996f。
- 只写 `research/qoi-next/rgba10/` 与 ignored `bin/qoi-next-research/build-rgba10/`；未修改 `alpha9`、`review-rate9`、`c99ref`、`container9` 或用户文档。raw 引用 ignored `build-alpha9` 下已有 45 项，只读。
- 45 项清单：[items_rgba10.tsv](items_rgba10.tsv)（匿名 ID、尺寸、像素数、review 估算列、raw 相对路径、QOI 基线字节）。raw/PNG/实际码流/编译物不入 tracked。

## 2. 冻结格式（bit-exact 全文见 [FORMAT.md](FORMAT.md)）

### 2.1 容器与版本
- magic `QNA9`（51 4E 41 39），**version=2**，layout=0（RGBA32），flags=0x01（ALPHA），header_bytes=20；20 B 头（CRC-32/ISO-HDLC over bytes 0..15）+ LSB-first 载荷 + 12 B 尾（`payload_bits` u64 LE + payload CRC-32 over 含零补齐的全部载荷字节）；总长恰为 `20+ceil(payload_bits/8)+12`，尾后无字节。
- 旧 v1 解码器（未修改 alpha9）读到 version=2 → `ERR_VERSION`；新解码器读到 version=1 → `ERR_VERSION`（不进入载荷、不静默改义）；new 对 version=2 layout≠0 → `ERR_LAYOUT`；flags/header_bytes/dim 等非法值分别拒绝。
- v1 中 `0xC0..0xFD` 实际全被旧 C++ 当非法 QOI 码字拒绝（旧 FORMAT 只列 0xFC/0xFD，以旧实现为准在 FORMAT §1 补全）；v2 把 `0xC0..0xDF` 定义为引用，`0xE0..0xFD` 仍 `ERR_QOI_CODE`；`0xFE`/`0xFF` literal 保留。

### 2.2 17 bit 引用、hint 与状态
- 仅替换 MASK / 短尾中原来会选 **0xFF + RGBA 40 bit** literal 的位置；INDEX/DIFF/LUMA/RGB 的选码、GW8、RUN、MASK、COPY_UP、短尾、透明像素隐藏 RGB、prev/color 状态更新与 alpha9 一致。
- REF17 位布局：8 bit `0xC0|(slot&31)` → 1 bit `slot>>5` → 8 bit 新 A；总 17 bit。解码 `v=color[slot].RGB<<8|A`，再按完整 RGBA `color[(3R+5G+7B+11A)&63]=v`、`prev=v`。仅此一张 64 槽 color 表，无第二张解码表；指向零初始化槽（RGB=0）合法。
- 编码 hint：64×1 B 零初始化。每个 `v!=prev` 的像素（GW8/COPY_UP/MASK/INDEX/短尾全路径，即使该组最终选 GW8/COPY_UP）先在**更新前**的 color 表上取 `h=hint[(3R+5G+7B)&63]`；若 INDEX 不成立、`A!=prev.A` 且旧 `color[h].RGB==v.RGB`，写 REF17(slot=h)；否则照旧 literal。随后 `color[qoi_slot(v)]=v; prev=v; hint[rgbkey]=qoi_slot(v)`。h==slot 且旧槽 RGB 不同必须回落 literal（测试覆盖）。
- 解码器无 hint：普通像素（GW8/COPY_UP）仅 v!=prev 更新 color/prev；显式 QOI 码字（含引用/INDEX）解码后总是更新 color/prev。
- 预算：COPY_UP 仅 y>0 且 4W≤49152；RUN 1..256 组且不跨行；GROUP 代价比较、相等取 GW8、equal_up 强制 COPY_UP 等均与 alpha9 一致。详见 FORMAT §5–§7。
- **GW8_4 残差位序（文档勘误，verify10 独立复核）**：残差为 **pixel-interleaved**：对 k=0..7 依次写 `R-G(w_r), G(w_g), B-G(w_b), A(w_a)`（各字段 LSB-first）；宽度码顺序仍为 `(R-G, G, B-G, A)`。不是 channel-major。alpha9 v1 实际流与 RGBA10 实际流（含 real_icon_ignore 第 0 组）均只能按像素交织解码回 raw；本实现 `qn_rgba10.hpp` 的编解码循环本来就是像素交织，故本次只修 FORMAT/REPORT 文字，不改代码/码流/任何结果数字（30,727,781 B、45/0/0、最小余量 103 B、4,624 checks/0 failures 均不变）。

### 2.3 协作同步
- 已把冻结的版本/码字位序/hint/拒绝规则发给 c99ref10，并在 FORMAT 落盘后同步路径；与 container10 确认 QNA9 v2 实际流仍是自容器，QNC2 仅工具层承载同一 payload 位串/零补齐规则，容器字段由 QNC2 规范另行定义。

## 3. 实现与产物

| 文件 | 作用 |
|---|---|
| [qn_qna9_v2_common.hpp](qn_qna9_v2_common.hpp) | v2 容器常量、状态码、CRC、头构造 |
| [qn_rgba10.hpp](qn_rgba10.hpp) | 标量 Encoder/Decoder、QOI 选码（含 REF17）、hint、统计、校验 |
| [qn_rgba10_buffers.hpp](qn_rgba10_buffers.hpp) | vector 缓冲区 encode/decode_alloc 便利 API |
| [rgba10_tool.cpp](rgba10_tool.cpp) | CLI `encode` / `decode` / `verify`（JSON、SHA、stats） |
| [rgba10_test.cpp](rgba10_test.cpp) | 4,624 项自测（矩阵/语义/构造码流/错误/版本/截断） |
| [rgba10_compare.cpp](rgba10_compare.cpp) | 45 项实际候选流 vs 原版 QOI RGBA 实际完整流、SHA、回环、CSV |
| [build.sh](build.sh) / [run_all.sh](run_all.sh) | 构建与全流程复跑；只写 ignored build + tracked 结果 |
| [summarize_rgba10.py](summarize_rgba10.py) | 落盘 SHA/长度、CLI 日志、估算对照与 summary 生成 |

CLI（ignored，已冻结）：`bin/qoi-next-research/build-rgba10/rgba10_tool`

```
rgba10_tool encode --id <id> --width W --height H --raw <rgba32.raw> --out <stream.qna9v2-rgba>
rgba10_tool decode --id <id> --stream <stream> [--out <raw>] [--expect <raw>]
rgba10_tool verify --id <id> --width W --height H --raw <raw> [--stream <既有流>] [--stats]
```

实际候选流位置（ignored）：`bin/qoi-next-research/build-rgba10/streams/rgba10/<id>.qna9v2-rgba`；实际 QOI 流：`.../streams/upstream/<id>.qoi-rgba`；解码产物：`.../decoded/`。

## 4. 自测与错误语义（实际运行）

`bash research/qoi-next/rgba10/run_all.sh` 结果：**checks=4624 failures=0**（[results/test.json](results/test.json)、[results/test.log](results/test.log)）。

- **矩阵**：25 个尺寸 × 8 种图案 = 200 例，全部编码/解码回环逐字节相等、头/尾/CRC/padding/bit 账目/确定性通过；统计模式全相等。合计触发 GW8 54,098 组、RUN 23,470 组、MASK 14,453 组、COPY_UP 12,955 组；qoi_index=2,007、diff=5,694、luma=1,321、rgb=1,843、rgba=30,627、ref17=80,665，全部码字路径均被实际触发。200 例编码器 hint/color/prev 最终状态均等于独立按原始像素计算的 oracle（含 GW8/COPY_UP/INDEX 路径）。
- **冲突**：首透明像素非零 RGB 与零槽 RGB=0 冲突→RGBA literal（1x1，41 bit）；h==k 且旧槽 RGB 不同的陈旧槽冲突→必须回落 literal（纯 pick 与整行回环双重断言，qoi_ref17=0、luma=1、rgba=1）；相反同 RGB 不同 A 命中→REF17 并按新完整 RGBA 写另一槽，再次引用成功。
- **首个透明像素**：`(0,0,0,128)` 1x1 → REF17 slot0（17 bit，总 35 B 流）；`(0,0,0,0)` → INDEX slot0（9 bit）；`(7,0,0,0)` → RGBA literal（41 bit）。
- **褪透明但 RGB 各异**：64×4 全透明但隐藏 RGB 各异的 raw 实际回环 `dec==raw` 逐字节相等；首透明像素非零 RGB 用 literal 保留。
- **非整组短尾**：W=9,H=1（8 个 prev + 透明像素）→ RUN(10 bit) 后短尾 same=0+REF17(17 bit)，payload_bits=28、raw_tail_pixels=1，回环相等。
- **跨行状态**：构造 8×2 流：第 0 行 MASK literal 设置 color[53]；第 1 行 MASK 首像素 REF17(slot=53, A=0) 取上一行槽，解码逐字节等于期望；另以 8×3 编码验证 COPY_UP 行更新 color/hint 后下一行引用成功。
- **GW8 / COPY_UP / INDEX 交互**：专门 16×1 图案（第 1 组 GW8，第 2 组 MASK 用 GW8 像素建立的 hint 引用并 INDEX）验证 gw8=1/mask=1/ref17=1/index=1；8×3 COPY_UP 图案验证 copy_up=1/ref17=1/index=1/changed=5 且 decode 相等；3×2 INDEX 图案验证 INDEX 把 hint[0] 从 12 更新为 24、后续引用使用新 hint（最终回环+stats+oracle）。
- **非法码字**：`0xE0..0xFD` 共 30 个值在 MASK 与短尾各逐一构造，均 `ERR_QOI_CODE`；`0xC0..0xDF` 全部 64 个 slot 在高/低位两种组合逐一构造解码成功（零初始化槽 RGB=0 合法）。17 bit 引用缺高位或缺 A 的构造流均 `ERR_BITS`。
- **截断/CRC/尾**：4 条实际编码流与 1 条构造引用流的**每一个严格前缀**（共 694 项截断节检查，含全流 OK 复核）全部被拒；payload CRC、header CRC、尾后追字节、错误 payload_bits、非零 padding 均按预期非 OK/对应错误码；容量查询与 raw_cap<raw_len、空 stream/长度分层、magic/version/header_bytes/layout/flags/dimensions 全部逐项断言。
- **RUN/COPY_UP 预算**：RUN 超剩余组 `ERR_RUN`；y=0 COPY_UP `ERR_PREFIX`；W=12288（4W=49152）构造 RUN+COPY_UP 全 1536 组实际解码 OK；W=12289（4W=49156）构造 COPY_UP `ERR_PREFIX`；W=12289 编码器实际编码跑出 copy_up=0、roundtrip 相等。
- **版本拒绝**：旧 alpha9 v1 流旧解码器 OK（未改），新解码器 `ERR_VERSION`；新 v2 流旧 alpha9 解码器 `ERR_VERSION`、新解码器 OK；仅含 RUN 的“classic-only” v2 流旧解码器也 `ERR_VERSION`（版本门不依赖是否出现引用）。

## 5. 45 项实际流比较（原版 QOI RGBA 未改）

### 5.1 总览（全部实际编码完整流并回环）

| 指标 | 实际 |
|---|---:|
| 项目数 | 45 |
| 原版 QOI RGBA 实际总字节 | 41,229,854 |
| RGBA10（QNA9 v2）实际总字节 | **30,727,781** |
| Δ = RGBA10 − QOI | −10,502,073 |
| QOI / RGBA10 比值 | 1.341778 |
| 胜负（严格小于 QOI） | **45 / 0 / 0** |
| 最小余量 | **r9a18：103 B**（588 vs 691） |
| 次小余量 | r9a06：135 B（600 vs 735）；r9a08：152 B（835 vs 987） |
| 估算总字节（review `rgba_hint17`） | 30,727,781 B |
| 实际−估算 | **0 B（45/45 逐项相等，最大绝对偏差 0 B）** |
| 原版 QOI 回环 exact / 与上一轮 QOI 基线字节一致 | 45/45 / 45/45 |
| 候选流回环 exact / 统计一致 / errors 空 | 45/45 / 45/45 / 45 |

分组（同一实际口径）：legacy15 15 项 15 胜（2,792,912 → 1,533,549 B）；round8_alpha 3 项 3 胜（12,888,896 → 10,708,211 B）；round9_holdout 27 项 27 胜（25,548,046 → 18,486,021 B）。

诊断计数（仅说明码流构成，不是性能结论）：全 45 项 qoi_ref17=136,468 次、RGBA literal=106,807 次、INDEX=2,564,916、DIFF=3,393,930、LUMA=474,706、RGB=109,658；完整组总计 GW8 1,724,477、RUN 2,317,855、MASK 1,568,835、COPY_UP 149,061。

### 5.2 与估算的偏差说明

实际总字节与 `review-rate9/alpha.csv` 的 `rgba_hint17` 估算总字节及全部 45 项逐项值完全一致，偏差为 **0 B**。原因是本轮实现严格采用该估算所建模的同一套规则：只对原本 40 bit RGBA literal 做单次 hint 探测、旧 color 快照验证候选 RGB、REF17=17 bit、其它选码/模式选择不变，且完整流字节数=32+ceil(payload_bits/8)。由此没有需要解释的逐项偏差。估算仍只是估算；本节的数字来自实际编码/回环/比较（见 `results/comparison.csv`），不是把估算当实测。目标 30,727,781 B、45/0/0、最小余量 r9a18 103 B 均以实际达到。

### 5.3 逐项 actual / Δ / 判定 / SHA-256

| id | W×H | QOI RGBA B | RGBA10 B | Δ B（候选−QOI） | 余量 B | 判定 | qoi_ref17 | RGBA10 SHA-256 | QOI RGBA SHA-256 |
|---|---|---:|---:|---:|---:|---|---:|---|---|
| real_icon_answer | 96×96 | 2,994 | 2,146 | -848 | 848 | 胜 | 342 | 84ca032886a5172c1a3dacf11f2d2ecf6d2fb892417f1387123758382f2260e8 | d1d87f57121173b2d8942fa9383a9e0eb9303889106c45de130a062c91ba896d |
| real_icon_ignore | 96×96 | 2,903 | 2,295 | -608 | 608 | 胜 | 350 | f60c5bb025290e6e1cc88c04307c8ef1cb2809dd135ae2c09f39be1a46acae75 | c2b2797987009970d71a2957afbd9313687e74bc5234c9e83dad1935d15f6583 |
| real_icon_ribbon | 256×256 | 8,370 | 6,900 | -1470 | 1470 | 胜 | 814 | 36dd007c7299590132b035c0ceb5af1149ded40e9da2ffd82d76231585b4d980 | 1da6e634508077bf0c0dd83465624046c0d22e0164dd8f43769d06f51d254bf8 |
| real_icon_family | 256×256 | 8,937 | 8,708 | -229 | 229 | 胜 | 636 | afb2f6d0e7aef5e3157c13303e04c18ada41cf220f169a879932dcd68072d04a | 0ed5b3228e4075ee0b98adbe7727adb4ce8b08591893f1551d478cf4d047c2cd |
| real_icon_tinytile | 284×284 | 39,387 | 21,815 | -17572 | 17572 | 胜 | 560 | 06f70e71360c4246ad6065e48fcc5e5e47d533592e454d386401f60c0c1c53c0 | f138e4bd45e9eb8809526b42c3ce9fa1fa08e95c98d551c98321dc1e47fe599d |
| real_icon_splash | 2480×1200 | 180,814 | 79,684 | -101130 | 101130 | 胜 | 1785 | 3dcdc8801551c81f12283912dbbfe5738bb9829659d9c1cca66139398565f816 | af2a92409477df47911d3562ec26836f20d9757986d9f1eeca58471a60c5a649 |
| real_icon_icecream | 1080×1080 | 379,861 | 319,964 | -59897 | 59897 | 胜 | 1193 | cf0de5895621c053d28e71764cd08a5e306b2bfedbb38a71d4648d8388e8f0fe | d852d0a22e4358033d0bafdd32183cb0fa087ed5174c7c83b2e45689b24e07fe |
| real_ui_card_paused | 414×260 | 130,852 | 111,632 | -19220 | 19220 | 胜 | 0 | b18ef60780c246f2769b7c4819f7aac6da587c407d803fd610f9dddee41dc947 | ffed783d65842f060484b42cb29b981006fcf1200d24ee9822c241b4b05b625d |
| syn_text_strip_aa | 1536×384 | 103,937 | 60,577 | -43360 | 43360 | 胜 | 9334 | df4c1282cc411b01146b7ba1379d2e1ce086c905a633bb5a8934d855bae2e103 | 30436ab4d92e96ca6e19e31f94ef7a3602b41d28a6545b370ee891db8ac240dc |
| syn_alpha_ramp | 1024×512 | 891,522 | 487,463 | -404059 | 404059 | 胜 | 31303 | 3c6188100d6e563badc3cbc80d248cf1aa5e388e4fdbd2b8c8738fcc4b89c2e0 | 5c507ae745d83be00fa23accda292c986ac272c9a590ede0e93a4f21cc91331e |
| syn_alpha_radial | 768×768 | 978,682 | 378,038 | -600644 | 600644 | 胜 | 9565 | 2ac515ba82689cdfcaa5481190bf55f2813e4af463113bf41a2cecc5c54d3757 | 9f062973605a488ae1c20d30f5bd27a648171291baeaf0779429d38d8b75e242 |
| syn_sprite_flat | 512×512 | 21,201 | 17,081 | -4120 | 4120 | 胜 | 4 | 0f229d749b30c803fa03552b4d6be62695a739b0f54a386e5d1ec78c4e4f1e3d | 33e718740dee988009c435a1574ec17442dfeba5973699f0d4720e0cad7faf2f |
| syn_icon_antialiased | 512×512 | 41,286 | 36,533 | -4753 | 4753 | 胜 | 271 | 98c33dbf536be5d5bf640e49cc07e10c7f4a8f9edef541479b6bdb8cadb6e33e | 4c12332e61bba11e6932831a7e740f6d8ac8006095961bed5c4d211412be5069 |
| syn_flat_transparent | 256×256 | 1,081 | 354 | -727 | 727 | 胜 | 0 | d4f268231830c5957e84fefa08fba1961d73bc3c6d0ff569cb60d57fdd15377e | 7ab21ef9a3208f4712a0834362f344a9ff6bae887bf840d2582c69400b456a42 |
| syn_flat_semitransparent | 256×256 | 1,085 | 359 | -726 | 726 | 胜 | 0 | cc9e978b8452d36eacaef6cb12f5e9af3e84ab1940b0ffeae3c687dedaf3b18d | a056c12209436733de6e063c4c17d27f9137274a5e9d4aca921f5d87d0bdafb8 |
| r8win00 | 1282×721 | 1,217,277 | 1,097,194 | -120083 | 120083 | 胜 | 46 | 44ed3b4ee3892aaa61fe242ab86ceb92d4de61c2c46b13a6f17c9049e3213f04 | 61ed4b19f19b7e455a1448a0188fab78e5cb1a9b3aeace0677d99ae879694afc |
| r8game09 | 3840×1824 | 5,339,745 | 4,297,590 | -1042155 | 1042155 | 胜 | 22512 | 1d3fc77cfd25e5ac68b730c509de8e1f2c22752d8e27593c6100b173be06fb7e | 13fe9b4609ffbea5d3718660bedc148270d96f58303b04051540c99a17ca8b86 |
| r8game11 | 3541×1698 | 6,331,874 | 5,313,427 | -1018447 | 1018447 | 胜 | 15749 | bcdb6cd08aafc42d2be0cdab45ce5fb3fb4c27b3144efd5d788fcebc418d310a | 89c7b95ac6d64a803555be7661e5fe1e6b90797b7ba43cc94e8104b454d61a32 |
| r9a00 | 1152×2048 | 3,691,162 | 2,764,822 | -926340 | 926340 | 胜 | 2797 | a20d2823fb75e84d68c7b45f01a371fb198f73b8462b8eec09c6e877aaac3049 | 3894060567ce10e5ff01b2d3b2223dd484eef524b37cc9705430f1caa9c02ee5 |
| r9a01 | 1152×2048 | 4,448,813 | 3,545,394 | -903419 | 903419 | 胜 | 1770 | 5332abd53938b622052304ef8866512ee25ffc58fbe4d6365a126ade903a989a | 0b4945946093f0bbee2f486fd5e4983a00c34d2783e1423bd57592b860e9b779 |
| r9a02 | 1152×2048 | 4,705,220 | 3,616,060 | -1089160 | 1089160 | 胜 | 3538 | c4893208137366ecfb50893504af67f0be9e560f8532884c97b8091ef1fc7f59 | 7775e35e6238f6f105dceb7e8d5a7361f9f314506ea28eacb3b563043143e3c6 |
| r9a03 | 1152×2048 | 3,380,250 | 2,643,821 | -736429 | 736429 | 胜 | 2243 | 8898a5d3ac0c99b70dbc5e3f19801930feeb65b23d4f497789d08627faf8ae23 | 71234d7226f093c26a9310e9bce3d93bb6e2dc3463f4798e3057e4470df5eb7b |
| r9a04 | 30×30 | 1,054 | 882 | -172 | 172 | 胜 | 68 | c0aa00ca3754e289eb034a7ccea42c70fdb2c9a66c0ea7cd79e299f1a05e219d | 5d44e3e52f7b6880b3f12e76a26cc04f1bfb85afd6cbe94babd8117cab5a2c37 |
| r9a05 | 30×30 | 721 | 556 | -165 | 165 | 胜 | 61 | 4a244bfe58274d3a052a92e31bdfb494512e6dcaacb7db74a36ca3760d7da36c | 8531a3a1c2214e1f14bc4cb49f0f3642c682c6b6258cb4c6f0b8875efde96cff |
| r9a06 | 30×30 | 735 | 600 | -135 | 135 | 胜 | 61 | 2c8c3f7cf9a4cc84058df72e32de291464c4f7418a5a2369c212498dfcc18ab1 | 06585579f2174bb33d3a69250a781706d237a08986be2d3f628015a464a7d076 |
| r9a07 | 30×30 | 1,027 | 856 | -171 | 171 | 胜 | 65 | c03e9be12930286cfdf916ab1b014b52cf7c9d40b5b756c782a14e691c336881 | bd5bcaf1ad88f54a86d66d14f7c5f815d2ee209189434fe2fe52485c22c7435a |
| r9a08 | 30×30 | 987 | 835 | -152 | 152 | 胜 | 64 | 8448a75faa96cf8e5ee7c5a58581eaef5c675df2585b0c5b93d8e049e2939c09 | 2085af2c1a7e25920d8ce5c5eaaa828bc78d540780ecda87b622c74f3085607a |
| r9a09 | 30×30 | 846 | 659 | -187 | 187 | 胜 | 80 | b02fd258f9cd919c8baee0cc39c06bffe4d0744ed4b749eaaae851b4759daeb3 | 0679d7444eda536b1722c0baa56f75754fa2988956de5b9981016d6b22e942fd |
| r9a10 | 30×30 | 893 | 735 | -158 | 158 | 胜 | 68 | b19d9f1892b0014b2b7529d8670405ccba8838675a62d135894d989d761c70ea | 6af845cc498182773ea9e55827d57a09d964fa6a436d28fece27e5d464920977 |
| r9a11 | 30×30 | 805 | 575 | -230 | 230 | 胜 | 58 | afb63a503d47a7789804fd6002319fffac5c06d84845f306b4fb5db36f1d14d3 | ab1f5d22ee3d6c947555b4c6a2158250de67463e2b6e8b345cc338b62e5517c9 |
| r9a12 | 190×38 | 17,496 | 11,525 | -5971 | 5971 | 胜 | 482 | 033e297dc2fd8c759a3b3665f357e964363c6910cb4c32fd833c4d6d225160fe | f6586f8eda62307a51111624958abceb4f94d953e4483fd1d3e7b29d6d11ef1e |
| r9a13 | 256×256 | 7,571 | 5,932 | -1639 | 1639 | 胜 | 857 | 700f33d87a1837ec929b45e8d8709dae6c0de5e908c42864278beddaf5357076 | 6d93f796d448927566df479edd50671e3e167c269ddcdf338890d614a8ccdaf5 |
| r9a14 | 128×128 | 3,085 | 2,801 | -284 | 284 | 胜 | 261 | 98a7a99fe96847ec4ac667a53f5a0497b8bb2edd5479c30c76e9f24fd53c64b4 | 131cb772204a8ad4a423fd51afbbdc8518a3c4a4a213a6f427e5288daa06e5d3 |
| r9a15 | 176×176 | 3,318 | 2,320 | -998 | 998 | 胜 | 309 | e4bf0ffe9458e6231038188cb8dedb4fb461fca2381c259c867b6a5ab84ff03c | 4263490a9171524231348c5c32af643fc02b56b6aa13ded42046b83d0f3dff35 |
| r9a16 | 176×176 | 2,663 | 2,064 | -599 | 599 | 胜 | 194 | c7d66e89a5a998e942482fac52fe2a56a9d3e24b9ac72a15d64fcd4730b6eef0 | a51ef0e9cb44600142aed7674a2fb9eb5ee8c02d1518d8b193b0434ea14bf929 |
| r9a17 | 50×50 | 1,133 | 833 | -300 | 300 | 胜 | 83 | f2e318ca5f7f80bd4210a60eec10e6fcb3e180b2f7826360344ac7fc9f3cf716 | 1c54aebfc8fca55ad934eddf51c8893d7e320d3da9436ee50a5716c63062aa96 |
| r9a18 | 150×150 | 691 | 588 | -103 | 103 | 胜 | 2 | fbd5ff49496ea9f48ec27d8e42be2a083c37a0c7f1d0b6dc67dc6edacd30d70b | f1561eef854231723a888f69efa7ce28d6c1837f51400bf2deefb02bc9774d3b |
| r9a19 | 72×72 | 1,313 | 945 | -368 | 368 | 胜 | 103 | 12214856be30c6be0f4f7c4d85da23360d52cb23cc1208a4176dfe0e2f91bef5 | 8fd2f08550f6a20a2e578447e904feb246ca8947d54735d76e17496e54c6c4f1 |
| r9a20 | 1536×1536 | 2,556,127 | 1,575,846 | -980281 | 980281 | 胜 | 9070 | 83ded3562c670bda6371b063668513f2c28a5721b7690c64248924337e977d38 | 749ffd7b864eb5ed6d1c187f3d0964d645d2474caa798256a3782421b03834cb |
| r9a21 | 1536×1536 | 1,938,922 | 1,460,271 | -478651 | 478651 | 胜 | 5067 | be300f70625be556c84a0e7a7a8130ccfc221d585e41b992052a80de217cf26a | 2f1bb912e06d29d554711911de6c51efcd37a8cc476829f27bbdca372f1361b7 |
| r9a22 | 1536×1536 | 3,707,442 | 2,116,311 | -1591131 | 1591131 | 胜 | 10374 | 007945330296ec31bed5587d39bebb63cc702709448c6eb4d28daa1dd58a95f6 | 9335832972c06ae039d12a71a27c209e7bfc0bc12a0e9e598cb4650e853f12e5 |
| r9a23 | 2480×1200 | 221,664 | 119,646 | -102018 | 102018 | 胜 | 1246 | fe9e9099fbbb9ffaa7829b2f661f87ff57c65fc17392734a07bffe0fdf41d8b6 | f3936aace8701dae6355733e2f7542e502bc9d2af1afe02f55320bfdf8a21b69 |
| r9a24 | 2480×1200 | 256,574 | 153,882 | -102692 | 102692 | 胜 | 601 | 4c469ac9c19f6060cad38c4352785dcc3fbc779a3f4d8da434c41aa6455c325d | 7da04c5e964eabfc1f53f2e8497c811de87e8799098516b151c09d417bf5fd2f |
| r9a25 | 1208×1224 | 172,793 | 114,262 | -58531 | 58531 | 胜 | 921 | 7c7e5ace2a8af6554f4730635c85e331f48baaf96c8431d714f411d4bd0da2c5 | 7ad2eb51cc15026a0138a552087457ebb0201c8eb46940e617c5ece97341eb5d |
| r9a26 | 1224×966 | 424,741 | 343,000 | -81741 | 81741 | 胜 | 1561 | 87673fecd2b763a57411e4c7379a3ff30a6a1d54695f749a0c3a28861e334e63 | aef2c02ba9a8dc3878acc78bec7d5d41c8f6397f906a95e2a563186b395bcbb1 |

说明：Δ = RGBA10 字节 − QOI 字节（负为更小）；余量 = QOI − RGBA10。以上完整流 SHA-256 均由实际落盘文件重新计算并与 CSV 对照（候选 45、QOI 45、raw 45 全部一致）。逐项估算与 raw SHA 见 [results/estimate_vs_actual.csv](results/estimate_vs_actual.csv)；机器可读全量字段见 [results/comparison.csv](results/comparison.csv)；中文摘要见 [results/summary.md](results/summary.md)。

### 5.4 原版 QOI 未改与回环

- QOI RGBA 由仓库未改 `third_party/qoi.h` / `benchmark/qoi_ref.cpp`（channels=4、colorspace=0）实际 `qoi_encode` 生成完整流并实际 `qoi_decode` 回环；本轮实际 QOI 字节与 review `qoi4` 45/45 相等，也与清单 `legacy_qoi_rgba_bytes` 45/45 相等。清单说明：原 alpha9 清单仅 legacy15 有该列，round8_alpha 3 项与 round9_holdout 27 项原为空，本轮用 review `qoi4`（上一轮实际 QOI 字节）填入作为对照；SHA-256 与落盘本轮实际流一致。
- 候选流由本实现实际 `encode_rgba10_buffer` 生成并实际 `decode_rgba10_alloc` 回环逐字节相等，encoder/decoder 模式与 qoi 计数相等、bit 账目与尾 `payload_bits` 相符、CRC/零补齐复核。
- 独立 CLI：`results/verify_streams.jsonl` 90 行 = 每项 `decode`+`verify` 各一条；45 条 decode 全部 `OK` 且 `expect_match=true`；45 条 verify 全部 `roundtrip=exact`、`stream_match=true` 且 SHA/ref17 与比较 CSV 一致。

## 6. 已知限制 / 未做

- 45 项是已读过的回归集；另一路 newdata10 新留出由 lead 协调，只读调用本 CLI/FORMAT，其结果不并入本报告的 45 项结论。
- 未测性能、吞吐、SIMD、CUDA；无此类结论。未实现/未叠加 22 bit 整表参考、A 差分或短 A 对照；不逐图挑方案。
- 提交物是 `research/qoi-next/rgba10/` 的标量参考实现与位流规范，不是 QOI Next 最终库接口或 QNC2 定稿；QNA9 v2 仅 layout 0 RGBA32。旧 v1 由旧 alpha9 代码继续处理，新 v2 解码器明确拒绝旧版本。
- `c99ref10` 正按同一冻结语法派生 C99 核心/工具层 QNC2 对拍（本报告不替其宣称完成）；协同消息已发送。

## 7. 复现

在 worktree 根目录（WSL）：

```bash
bash research/qoi-next/rgba10/run_all.sh
```

该脚本编译（仅写 `bin/qoi-next-research/build-rgba10/`）、跑自测、实际编码 45 项（写 `.../streams/`）、独立 CLI 逐项 decode/verify、重算 SHA 并更新 `results/`。需已有 45 项 raw（清单 `items_rgba10.tsv` 的路径，位于 ignored `build-alpha9` 下）与 g++/python3/WSL。

## 8. 交付清单

- 规范：[FORMAT.md](FORMAT.md)
- 实现：[qn_qna9_v2_common.hpp](qn_qna9_v2_common.hpp)、[qn_rgba10.hpp](qn_rgba10.hpp)、[qn_rgba10_buffers.hpp](qn_rgba10_buffers.hpp)、[rgba10_tool.cpp](rgba10_tool.cpp)、[rgba10_test.cpp](rgba10_test.cpp)、[rgba10_compare.cpp](rgba10_compare.cpp)、[build.sh](build.sh)、[run_all.sh](run_all.sh)、[summarize_rgba10.py](summarize_rgba10.py)
- 清单：[items_rgba10.tsv](items_rgba10.tsv)
- 实际结果：[results/comparison.csv](results/comparison.csv)、[results/estimate_vs_actual.csv](results/estimate_vs_actual.csv)、[results/summary.json](results/summary.json)、[results/summary.md](results/summary.md)、[results/test.json](results/test.json)、[results/test.log](results/test.log)、[results/compare.log](results/compare.log)、[results/verify_streams.jsonl](results/verify_streams.jsonl)
- 过程进度草稿已在收尾清理；本报告与results为保留证据。
- 实际流/编译物：ignored `bin/qoi-next-research/build-rgba10/`（不随 tracked 交付）
