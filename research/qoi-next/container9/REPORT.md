# QNC1 统一容器、流式解码与工作区实测报告（第九轮 / task-46）

工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`，第八轮基线 b15eaee。按 [review-rate8](../../../bin/qoi-next-research/review-rate8/REVIEW.md) 的“验收前的边界”与 task-46 执行。写入范围仅 `research/qoi-next/container9/` 与 `bin/qoi-next-research/build-container9/`（ignored）；未改动 rgb8/yuv8/yuv9/alpha9 源码，未 `git add/commit/stage`。P2 SIMD/CUDA/LZ4 未涉及。

## 0. 结论摘要

- **审计**：QNRG、QNY8/QNY9、QNA9 都是 20 B 头 + 12 B 尾，但 magic/version/layout/flags 布局、头内是否存 raw_size/header_crc、尾字段宽度、CRC 覆盖、错误命名和 alpha 语义互不相同；详见 [DESIGN.md](DESIGN.md) 第 1 节。
- **统一容器 QNC1 v1（草案）**：20 B 头（magic `QNC1`、version 1、layout 0/1、u16 flags、w/h、header_crc32）+ 12 B 尾（u64 payload_bits、全流 CRC32）；layout 只表基础颜色布局，flags bit0=ALPHA，bits1..3=syntax（0 QNRG/RGB8、1 QNY8、2 QNY9、3 QNA9 RGBA32、4 QNA9 YUVA420P），bits4..6 为 YUV9 三开关镜像，bits7..15 保留必须为 0。所有未知/冲突组合显式拒绝；旧 magic 在统一解码器返回 `ERR_LEGACY`，只经显式适配器迁移。
- **真实流验证**：round8 新留出 59 项全部通过迁移与流式解码——RGB24/QNRG **59/59**（373,124,116 B，与已发布实际流长度 59/59 一致）、I420/QNY8 **59/59**（176,862,032 B，59/59 一致）、I420/QNY9 flags=7 **59/59**（174,472,953 B，与 review-rate8 三项组合留出集总字节 174,472,953 一致）。三种模式各 **101/101** 个 chunk 测试（7 个样本 × 7 种分片 + 其余 52×整条）全部逐字节无损；全部 177 条流头校验/migration/整条流式解码/提交均为 OK。
- **流式状态机**：自测 **6,909 checks / 0 failures**，840 个形状/模式 fuzz 往返案例，60 行 chunk 矩阵全部通过且 **0** 次提前提交；6 个合成夹具的穷举负向测试 **6,570 例**（730 截断 + 960 头位翻转 + 4,304 载荷位翻转 + 384 尾 payload_bits 位翻转 + 192 尾 CRC 位翻转）**全部拒绝、全部未提交**。尾 payload_bits 损坏在尾第 8 字节（流偏移 N−4）报 `ERR_BITS`；尾 CRC 损坏一律在最后字节（偏移 N）报 `ERR_CRC`；头位翻转最迟在 20 B 处失败且不开始解 payload。
- **交付语义**：默认“未提交/不可交付”——tentative 输出只写调用方整幅 raw 缓冲，`finish()` 且 CRC/长度/补零/尾随全部通过才置 `committed`；QNC1 v1 不支持尾校验前逐块提交。QNA9 合法 alpha 容器在本流式原型上于 flags 字节返回 `ERR_UNSUPPORTED`（不忽略 A）。
- **固定工作区**：实测 `sizeof(qnrgb8::Encoder)=53,776 B`、RGB8 编解码堆分配 **0**；YUV8/YUV9 编码每次 **3 次**堆分配、恰为 **65,536+2w B**（w=64→65,664；w=65,536→196,608），解码 **2 次**、恰为 **2w B**（w=64→128；w=65,536→131,072）。同为约 100 万像素，宽 64→65,536 时 yuv8 编码 42.7–69.7 ms、解码 24.0–63.3 ms（单次、非正式吞吐；重跑值随并发变化）。**推荐调用方提供 workspace**（内存紧、无隐藏堆、无宽度硬上限/码率降级）；固定上限只作嵌入式可选封装；不建议把超宽禁用 UP 当主方案。约束建议改为“核心无隐藏堆；两行缓冲由调用方提供，上界 65,536+2w / 2w；RGB/RGBA 输出整幅由调用方提供”，即正式放宽“历史窗口大小与图像宽度无关”的字面要求。
- **复杂度预算**：原型非空非注释行（去 `//`、`/* */`）——QNC1 容器层 282 行 + 4 格式迁移 135 行 = **417 行**；流式状态机+3 个 parser 571 行（非最小参考核心）；测试/工具不计。已与 c99ref 协调：c99ref 最终单头文件 923 行（shared_core 135 + rgb_rgba 381 + yuv_qny9_yuva 382 + public_api 25；RGB/RGBA 516、含 API 541≤600；总 923>800 超 123 行），**建议统一容器/迁移层单列为可选预算，不并入 800 行核心**；c99ref 当前未实现 QNC1 读入口并作为缺口记录；最小 C99 估计头尾/CRC/校验 170–200 行、四适配 100–135 行。

## 1. 审计要点（完整表见 DESIGN.md §1）

| 维度 | QNRG v1 | QNY8 v1 / QNY9 v2 | QNA9 v1 |
|---|---|---|---|
| magic / version / layout | QNRG / 1 / 0=RGB24 | QNY8 /1 /0=I420；QNY9 /2 /0=I420 | QNA9 /1 /0=RGBA32,1=YUVA420P |
| flags | byte6=0x01 | QNY8=0；QNY9 byte6 bit0 短尾 GH、bit1 标签14、bit2 整行 COPY；byte7 reserved | byte6=0x01 固定 ALPHA；byte7 header_bytes=20 |
| byte16..19 | header_crc32 | raw_size u32 | header_crc32 |
| 尾 | u64 bits + u32 payload_crc | u32 bits + u32 total_bytes + u32 crc | u64 bits + u32 payload_crc |
| CRC | 仅 payload 整字节 | [0,total−4) 头+载荷+尾前8B | 仅 payload |
| 位序/补零 | LSB-first/帧末 | LSB-first/帧末 | LSB-first/帧末 |
| 短尾 | r<8 原始 24 bit/px | r<16 原始 8bit/样本；QNY9 bit0 用 n 样本 GH | RGBA 32bit/px；YUVA 8bit/样本 |
| 历史/整行 | COPY_UP 49152 B，w·3>49152 禁用 | 块 LEFT/UP；QNY9 bit2 每平面行 COPY | RGBA COPY_UP 32 B；YUVA 四平面每行 COPY |
| alpha | 无 | 无 | RGBA 4 字节交错；YUVA A 全分辨率在 V 后 |
| 错误命名 | `ERR_*` 大写 | 小写字符串类 | 类似 QNRG + `ERR_NESTED` |
| 分配 | 固定 53,776 B；解码调用方整幅 | 编码 65,536+2w；解码 2w（动态 vector） | 未在本任务实测（alpha9 另报） |

**统一冲突点**：QNRG 与 QNA9 的 CRC 只保护 payload，而 QNY8/QNY9 保护头+载荷+尾前 8 B；QNRG 头 offset 16 是 header CRC，QNY8/9 是 raw_size；YUV9 flags 与 QNRG flags 语义不同却同为 byte6。QNC1 用独立 magic + 明确 flags 位段解决，不能靠“试解猜档位”。

## 2. QNC1 原型与真实流结果

规范见 [DESIGN.md](DESIGN.md) §2–§3、§5–§6；实现 [qnc_container.hpp](qnc_container.hpp)、[qnc_legacy.hpp](qnc_legacy.hpp)、[qnc_stream.hpp](qnc_stream.hpp)。真实试验 [qnc_real.cpp](qnc_real.cpp)：用旧编码器从 round8 留出 raw 重新编码 → 迁移 → 头尾/CRC/长度校验 → 流式解码逐字节比对 raw。数据 `bin/qoi-next-research/data/round8/streams.tsv`（59 项 × rgb24+i420；只读）。

| 模式（syntax/flags） | 流数 | raw 字节 | QNC1 总字节 = 旧流总字节 | 与已发布核对 | 头/迁移/整条流式 OK | chunk 测试 |
|---|---:|---:|---:|---|---:|---:|
| RGB8 QNRG v1（syntax0, flags=0） | 59 | 1,161,307,146 | **373,124,116** | round8 RGB 实际流 59/59 等长 | 59/59 | **101/101** |
| YUV8 QNY8 v1（syntax1, flags=2） | 59 | 580,665,204 | **176,862,032** | round8 YUV 实际流 59/59 等长 | 59/59 | **101/101** |
| YUV9 flags=7（syntax2, flags=116=0x74） | 59 | 580,665,204 | **174,472,953** | = review-rate8 “三项组合”留出新留出总字节 | 59/59 | **101/101** |

- 每条流的 `qnc_bytes == legacy_bytes`（32 B 固定开销不变）、`header_ok=1`、`parse_status=OK`、`migrate_status=OK`、`stream_total_eq=1`（长度公式与全流 CRC 一致）、`whole_status=OK`、`whole_committed=1`、`whole_exact=1`：三模式各 59/59。汇总见 [results/qnc_real_rgb8.csv](results/qnc_real_rgb8.csv)、[qnc_real_yuv8.csv](results/qnc_real_yuv8.csv)、[qnc_real_yuv9.csv](results/qnc_real_yuv9.csv) 与 [results/summary.json](results/summary.json)。
- chunk 矩阵：每模式选 7 条（r8screen03, r8win01, r8screen06, r8screen08, r8screen04, r8win00, r8photo04）分别以 1/3/7/64/257/4096/整条分片；其余 52 条按整条分片：7×7+52=101 测试/模式，全部 OK 且逐字节相等、全部在 `finish()` 才 committed。其中 1 字节分片覆盖 7 条（每模式）完整流，输出与 raw 完全一致。1 字节分片耗时（ms）例：RGB r8win01 73.3、r8screen08 170.2；YUV8 r8win01 77.5、r8screen08 1094.9；YUV9 r8win01 42.4、r8screen03 18.6（原型耗时，仅供量级参考）。
- 头校验/CRC 独立核对：QNC1 3×1 手工样例（41 B，`header_crc=0xe7a3bbc1`、`tail_crc=0x1de61371`）与格式推导硬编码值逐字节一致；真实流每条 tail CRC 均由测试独立重算等于存储值。
- QNA9 alpha 映射探针 [qnc_alpha9_probe.cpp](qnc_alpha9_probe.cpp)：**27 checks / 0 failures**——RGBA32（w19×h3，210 B）与 YUVA420P（w19×h5，241 B）经 QNA9 编/旧解码回环后迁移，QNC1 字节数不变、payload 字节与 payload_bits 不变、唯一改变是 layout/flags/头尾 CRC；QNC1 流式原型对合法 alpha 容器返回 `ERR_UNSUPPORTED` 于 flags 字节（偏移 8）；QNA9 旧流在统一解码器判 `ERR_LEGACY`；QNA9 payload 位翻转/截断/flags=0 被迁移拒绝。

## 3. 流式解码与负向验证

实现 [qnc_stream.hpp](qnc_stream.hpp)；自测 [qnc_selftest.cpp](qnc_selftest.cpp)，输出 [results/negative_tests.csv](results/negative_tests.csv)、[results/streaming_chunks.csv](results/streaming_chunks.csv)、[results/selftest.log](results/selftest.log)。

### 3.1 合成夹具覆盖（6 个）

| 夹具 | 流字节 | 覆盖到的模式 |
|---|---:|---|
| rgbA-struct（19×3） | 88 | groups=6: GW8=2、RUN=2、COPY_UP=2；短尾像素=9 |
| rgbB-sparse（19×2） | 72 | MASK+QOI=4 组；短尾=6 像素 |
| yuv8A-struct（36×6） | 177 | 1159 payload bits；UP=8、LEFT=6、零残差 RUN=4、短尾块=12 |
| yuv8B-rand（21×4） | 162 | 1040 bits；UP=0、LEFT=4、短尾=8 |
| yuv9A-struct（35×5, flags7） | 123 | 721 bits；tag14=1、COPY_ROW=2 行、UP=7、短尾块=9 |
| yuv9B-sparse（35×5, flags7） | 108 | 603 bits；tag14=2、COPY_ROW=4、UP=0、短尾=7 |

### 3.2 分片、提交时序与穷举负向

- **分片矩阵**：6 夹具 × 10 种分片（1/2/3/5/7/13/64/257/4096/整条）= **60/60** 全部逐字节往返；60/60 feed 全程仅 NEED_MORE、0 次提前错误、**0 次在 finish 前 committed**；1 字节逐字节全流也保持未提交直到 finish。真实流 3 模式 chunk 101/101 见 §2。
- **截断**：6 夹具全部 N−1 个真前缀（共 **730** 例）全部 `ERR_TRUNCATED`、未提交；包括 0..头长前缀。
- **头位翻转**：20 B 头 ×8 bit ×6 夹具 = **960** 例全部拒绝；失败偏移 4..20 B，未解任何 payload（`payload_bits_consumed=0`）；无任何头翻转被拖到尾部 CRC 才发现。错误码分布例：rgbA `ERR_MAGIC:32, ERR_VERSION:8, ERR_LAYOUT:7, ERR_FLAGS:17, ERR_HEADER_CRC:96`。
- **payload 位翻转**：6 夹具 payload 全部 8bit=**4,304** 例全部拒绝、未提交。其中部分由语法/补零/位界提前发现（如 `ERR_RUN/ERR_QOI_CODE/ERR_PREFIX/ERR_GRAMMAR/ERR_PADDING/ERR_BITS/ERR_TRUNCATED`），其余在尾全流 CRC 处失败（例：rgbA 448 例中 410 个 `ERR_CRC`；yuv8A 1160 例中 926 个 `ERR_CRC`）；无一被接受或提交。
- **尾字段位翻转**：尾前 8 B 的 payload_bits 区域 8×8×6=**384** 例全部为 `ERR_BITS`，且失败偏移恰为 **N−4**（尾第 8 B 到达时）；尾末 4 B CRC 区域 32×6=**192** 例全部为 `ERR_CRC`，失败偏移恰为 **N**（最后字节）；二者均未提交。分布与逐夹具数字见 [negative_tests.csv](results/negative_tests.csv)。
- **API 语义**：尾随字节 → `ERR_TRAILING` 且未提交；`finish` 先于尾完成 → `ERR_TRUNCATED` 且错误粘滞；空 finish → `ERR_TRUNCATED`；`finish()==OK` 后才 committed；提交后再 feed 非 0 字节 → `ERR_TRAILING`。输出容量不足/空指针 → `ERR_CAPACITY`（头 20 B 处）；0 维/越界/保留位/alpha 无有效 syntax/feature 错配均按 DESIGN §2.7 指定偏移失败。
- **fuzz 往返**：形状 w∈{1,2,3,7,8,9,15,16,17,31,32,33,64,65} × h∈{1,2,3,5}：RGB8 224 例、YUV8 168 例、YUV9 全部 flags 0..7 组合 448 例（合计 **840**）— 旧编码→迁移→整条 QNC1 流式解码 exact+committed；大多数并测 1 字节分片。总计 **6,909 checks / 0 failures**。

### 3.3 流式解码器状态/内存

[DESIGN.md](DESIGN.md) §4 给出 API、状态、自定界与交付语义。要点：头 20 B 校验完才初始化 payload parser；每个新 payload 整字节在进入有界 bit buffer 时立即更新 CRC；位不足时只回滚当前单元的草稿（RGB 局部 color/prev 副本，YUV 直接重写同块），按缺失位数补载后重试；几何完成即自定界到 payload 尾，核对剩余补零 <8 bit 为零；尾前 8 B 到达即核 payload_bits，最后 4 B 核 CRC；EOF 才允许提交。状态大小实测 `sizeof(qnc::StreamDecoder)=51,752 B`（含 RGB 历史 49,152 B + 2,048 B bit buffer + 状态；YUV 不用历史但仍占该字段，未来可 union/条件化），属于固定状态、不随高度增长。bit buffer 上界：合法 YUV 最坏块远小于 2048 B；非法 unary/tag14 会在 255/4 规则处提前报错，不会无限增长。

## 4. 固定工作区：测量、三选项与建议

探针 [qnc_workspace.cpp](qnc_workspace.cpp)（WSL g++16 -O2，taskset -c 5，global `operator new` 计数，预分配测试缓冲排除夹具噪声；每宽度约 100 万像素、I420 raw≈1.5 MB、RGB raw≈3 MB；单次计时，非正式吞吐基准；results 中为最近一次重跑值）。结果 [results/workspace_measurements.csv](results/workspace_measurements.csv)、[results/workspace_options.csv](results/workspace_options.csv)。

### 4.1 实测 sizeof 与分配

| 对象/调用 | 实测 | 说明 |
|---|---|---|
| `sizeof(qnrgb8::Encoder)` | **53,776 B** | 含 history[49152]、obuf[4096]、color/prev/left/统计/CRC；x86-64 g++16 |
| RGB8 编码 / 解码 堆分配 | **0 / 0**（7 宽度全部 0） | 解码另需调用方 raw 3wh（+49,152 B 栈 history 不计堆）；RGBA 输出为 4wh（QNA9） |
| YUV8 编码 堆分配 | **3 次，65,536+2w B** | w=64: 65,664；640: 66,816；1,920: 69,376；4,096: 73,728；8,192: 81,920；16,384: 98,304；65,536: 196,608；峰值 live≈分配+24 B allocator 取整 |
| YUV8 解码 堆分配 | **2 次，2w B** | w=64: 128；1,920: 3,840；16,384: 32,768；65,536: 131,072；输出走调用方预分配 |
| YUV9（flags7）编码 / 解码 | 3 次 65,536+2w / 2 次 2w | 与 YUV8 同一分配结构 |
| `sizeof(qnc::StreamDecoder)` | 51,752 B | 流式原型固定状态；见 §3.3 |
| `sizeof(yuv8::EncodeStats)` | 1,040 B | 统计对象（非必需） |

### 4.2 窄→宽时间/内存取舍（约 100 万像素，单次）

- 快跑（较少并发）实测：YUV8 编码 42.7–69.7 ms；解码 24.0–63.3 ms；YUV9 flags7 编码 38.7–89.3 ms、解码 24.3–67.9 ms；RGB8 编码 34.1–52.8 ms、解码 34.6–49.2 ms。此前有三后台任务并发时同一脚本曾测得 YUV8 编码 66.0–114.0 ms、解码 45.1–98.0 ms 等较高值，说明绝对耗时受负载影响大；两次都没有随宽度显著上升（内容/分支、缓存、调度噪声主导；同一合成图案；非严格基准）。分配计数与字节数两次一致。
- 但内存从 w=64 到 65,536：YUV8 编码 65,664→196,608 B（+199%）、解码 128→131,072 B（+1023×）；RGB8 恒定 53,776 B + 调用方输出。**宽度只影响两行缓冲与输出，不影响其他状态或高度**；实际分配字节精确等于公式，未发现隐藏 temp。
- 特别地，w=65,536 时 I420 raw 约 1.5 MB（100 万像素）而编码 workspace 196,608 B；RGB8 65,536 宽触发 COPY_UP 关闭（w·3=196,608>49,152），流字节较同源码宽度的相邻样本无直接可比性，仅确认固定内存与新语法路径仍往返正确（探针 eq 检查）。

### 4.3 三选项对比

| 方案 | 编码 buffer（YUV） | 解码 buffer（YUV） | 实测/计算例子 | 优点 | 缺点 |
|---|---:|---:|---|---|---|
| A 固定上限 Wc 内联数组 | 65,536+2·Wc | 2·Wc | Wc=4,096: 73,728/8,192；Wc=8,192: **81,920**/16,384；Wc=16,384: 98,304/32,768；Wc=65,536: 196,608/131,072 | 真正固定 sizeof，无堆，无需调用方算 workspace；Wc=8,192 覆盖全部已测真实语料（最大宽 7,641） | 窄帧白付内存：Wc=8,192 时比按需多 24.8%（w=64）/18.1%（w=1,920）；Wc=65,536 多 2.99×/2.83×；8–196 KB 随对象常驻对 Cortex-A78AE 栈/嵌入式不友好；超 Wc 要拒绝或回退 |
| B **调用方提供 workspace（推荐）** | 65,536+2w | 2w | w=64: 65,664/128；w=1,920: 69,376/3,840；w=65,536: 196,608/131,072 | 精确按需、无隐藏堆、无宽度硬上限（至 65,536）；调用方选静止/栈/heap/arena；保持单遍；与 RGB 调用方输出缓冲语义一致 | API 需传 workspace 大小与指针；调用者负责生命周期/复用；现有 YUV8 `std::vector` 实现需改造（不改格式，可先提供 allocation wrapper） |
| C 超宽回退（固定小 cap，超过则禁用 UP/COPY_UP） | Wc≤8,192 内联 65,536+2·Wc，超过仅小状态 | 2·Wc 或仅输出缓冲 | 例 Wc=8,192：超宽时编码回退 LEFT-only；RGB8 已有 COPY_UP>16,384 禁用先例 | 固定内存 + 不用调用方传 workspace；常见宽度覆盖好（全部已测≤7,641） | 超宽码率下降依赖内容；YUV8 实测 holdout UP 块 8,760,664/36,249,814 ≈24.2%（左 55.7%、零残差 RUN 20.1%），禁用 UP 不是零代价；需要新语法规约/版本信令、重测码率，不能悄悄改；Wc 以下仍付固定浪费 |

### 4.4 推荐与约束表述（正式放宽与否）

**推荐 B：调用方提供 workspace。** 理由：(1) 单遍逐行编码/解码需要上一行做 UP/COPY_UP 是格式能力锚点，两行缓冲是信息下限，不可能既保留 UP 又让工作内存与宽度无关；(2) 固定上限 A 在所有窄帧/中帧上白付 6%–199% 工作内存（取决于 cap），且大 cap 对象（82–197 KB）难以安全栈放；cap=8,192 虽覆盖已测语料但会硬拒绝或降级未来超宽内容；(3) 超宽回退 C 会改变码率，需要独立格式信令和码率复测，不应作为主方案；它可作为 B 之外嵌入式固定档位的可选 profile（并且 RGB8 已有 w·3>49,152 禁用 COPY_UP 的既有规则保留）。

**建议正式放宽的字面约束**：把“固定内存。编解码核心不分配堆内存，历史窗口大小与图像宽度无关”改为：

> 编解码核心不进行隐藏堆分配。扫描/预测状态与高度无关；除固定状态（RGB8 Encoder 53,776 B）外，YUV 编码/解码所需的两条行缓冲由调用方显式提供，分别为 65,536+2w 与 2w 字节（w≤65,536 → 最大 196,608/131,072 B）；RGB/RGBA 解码输出整幅由调用方提供（3wh/4wh）；流式未提交输出亦在调用方整幅缓冲。全部字节数可静态公式化并校验。

放宽只针对“行缓冲大小与图像宽度无关”这一不可能同时满足 UP/逐行流式的字面要求，不放宽“无隐藏堆、可静态核算上界、单遍、无回填、与高度无关”。若 lead 决定保留 800 行/固定上限硬约束，则替代方案是 A 的 Wc=8,192 固定档（81,920 B）并接受超宽拒绝/回退需另定；**不建议**未经码率实测即冻结 C 或默默降级。

## 5. 复杂度预算估算（原型实测 + 与 c99ref 协调）

计数脚本 [count_lines.py](count_lines.py)（去 `//` 与 `/* */`、保留字符串内内容；非空物理行）。本工作流仅作估算，不是 c99ref 的最终计数。

| 文件/层 | 非空非注释行数 | 是否最小参考核心 |
|---|---:|---|
| `qnc_container.hpp`（QNC1 头尾/CRC/layout+flags/错误/小工具） | **282** | 容器层，建议单列 |
| `qnc_legacy.hpp`（QNRG/QNY8/QNY9/QNA9 迁移） | **135** | 可选迁移层 |
| 小计（容器+迁移） | **417** | 建议单列为可选层 |
| `qnc_stream.hpp`（流式状态机 + RGB8/YUV8/YUV9 parser） | **571** | 否（工程/后续） |
| `qnc_selftest.cpp` / `qnc_real.cpp` / `qnc_workspace.cpp` / `qnc_alpha9_probe.cpp` | 611 / 255 / 224 / 121 | 否（测试工具） |
| 参考（旧代码，只读未改）：qn_rgb8.hpp / yuv8_codec.hpp / yuv9_codec.hpp | 747 / 496 / 606 | 旧研究实现（含工具/错误名） |

与 c99ref 的协调：c99ref 口径同为“非空非注释物理行（include/宏/声明/表/校验均计，空行/纯注释不计）”，最终单头 `qoi_next.h` 923 行（shared_core 135 + rgb_rgba 381 + yuv_qny9_yuva 382 + public_api 25；RGB/RGBA 516、含 API 541≤600）已超 800 行 123 行；若把 QNC1 塞进同一单头，再增 150–250+ 行→1,100+，不现实。c99ref 当前未实现 QNC1 读入口，在 c99ref REPORT §3 记为缺口；QNA9 映射与我们的要点一致。**建议**：核心仍按旧/最终 profile 计（先决定删减 YUV9 非最终 flags 等），QNC1 头尾+CRC+校验+四适配作为**可选独立层**，预算单列；以我的 C++ 原型 282+135=417 计（非最小 C、含调试/工具/错误映射；纯 C99 最小可望 170–200 容器 + 100–135 适配），若 800 行为硬上限，则不能在核心内保留 QNC1 读入口，只能把统一容器列为后续独立模块并调整预算口径。最终由 lead/c99ref 决定；本任务仅提供实测依据与建议。

## 6. 产物与复现

- 设计/报告：[DESIGN.md](DESIGN.md)、[REPORT.md](REPORT.md)。
- 原型：[qnc_container.hpp](qnc_container.hpp)、[qnc_legacy.hpp](qnc_legacy.hpp)、[qnc_stream.hpp](qnc_stream.hpp)。
- 测试/工具：[qnc_selftest.cpp](qnc_selftest.cpp)、[qnc_real.cpp](qnc_real.cpp)、[qnc_workspace.cpp](qnc_workspace.cpp)、[qnc_alpha9_probe.cpp](qnc_alpha9_probe.cpp)、[summarize.py](summarize.py)、[count_lines.py](count_lines.py)。
- 构建/复跑：[build.sh](build.sh)、[run_all.sh](run_all.sh)。`bash research/qoi-next/container9/run_all.sh` 在 WSL 重编译并自测/探针/汇总；`RUN_REAL=0` 可跳过约数分钟的 177 条真实流重跑。编译物与原始流只在 ignored `bin/qoi-next-research/build-container9/`。
- 结果：[results/qnc_real_rgb8.csv](results/qnc_real_rgb8.csv)、[qnc_real_yuv8.csv](results/qnc_real_yuv8.csv)、[qnc_real_yuv9.csv](results/qnc_real_yuv9.csv)、[negative_tests.csv](results/negative_tests.csv)、[streaming_chunks.csv](results/streaming_chunks.csv)、[workspace_measurements.csv](results/workspace_measurements.csv)、[workspace_options.csv](results/workspace_options.csv)、[summary.json](results/summary.json)、[selftest.log](results/selftest.log)、[alpha9_probe.log](results/alpha9_probe.log)、[workspace.log](results/workspace.log)。

## 7. 局限与未完成项

- **覆盖范围**：真实流只跑了 round8 新留出 59 项（RGB24+I420，各 59）及 YUV9 flags=7 59 条；主集 175+105 未在统一容器下重跑（旧流已由第八轮独立复核；QNC1 迁移保持 payload 不变、只改头尾 CRC，仍建议下一轮在主集复跑/独立复核）。chunk 小分片矩阵只选 7 条小/中样本/模式，未对所有 177 条做 1 字节分片。
- **YUV9**：yuv9 源在本任务执行期间仍在收尾；我们据 yuv8-codec 冻结头尾与已落盘源码做映射。flags=7 全 59 条通过并与 review-rate8 总字节一致；flags 0..6 只做了合成 fuzz，无真实大样本全量 QNC1 迁移。YUV9 payload 语义若后续调整，QNC1 映射只需改 syntax2 语义引用，容器字段不变。
- **alpha9**：alpha9 FORMAT 已落盘，映射字段/扫描顺序与我们实现一致；其唯一后续 payload 修订是 RGBA 短尾由 raw32 改为 1-bit same + QOI RGBA 码字（仅 layout0 payload 内部，头尾/映射不变）。已用最终 alpha9 源码重编译探针复跑仍 **27 checks / 0 failures**；QNA9 只做了 2 条合成夹具的编码/旧解码/迁移/头校验，未跑 alpha9 真实透明语料，也未实现 syntax3/4 的 QNC1 流式 parser（原型显式 `ERR_UNSUPPORTED`）。
- **流式原型性能**：逐单元“尝试-位不足-补载-重试”的简单状态机为正确性原型；1 字节分片与大流整条解码在大图上耗时（全量 59 条 RGB 整条解码合计约 86 s，YUV8 约 71 s；并发任务影响），不代表最终吞吐；正式工程实现应做真正的可恢复 parser/continuation 或按字段状态推进。`qnc_real` 的 encode/decode 时间受并行三个后台任务与温度/负载影响，仅用于显示可运行与量级，不作为性能验收。全部 pass/fail 为逐字节结果与计数，不含时延阈值。
- **负向覆盖**：穷举 bit flip/截断只在 6 个合成夹具（6,570 例）上；真实流只做有效编码解码与分片，不做全部位翻转；未做随机畸形 fuzz 生成器（仅固定 sweep）与内存安全 sanitizer 全量跑（O2 构建；建议下一轮旁路 ASan/UBSan，尤其 streaming parser 的边界）。
- **错误码**：QNC1 统一错误码对少数旧错误只做归并（`ERR_GRAMMAR` 等）；真实损坏流触发哪一具体码取决于损坏位置与解析路径，报告只承诺“非 OK 且未提交”。旧 QNRG 的 grammar-delimited 尾随分类在迁移适配器中不复刻（适配器只接受 canonical 旧流）。
- **工作区测量**：基于 global `operator new` 计数与 `malloc_usable_size` 峰值，不是 RSS/硬件计数器；合成内容、单次计时、单机 WSL；无 AArch64/嵌入式实质堆栈测量。`sizeof(qnc::StreamDecoder)` 含未使用分支的 49,152 B RGB 历史，是原型布局；可优化但不影响固定内存结论。固定上限/超宽回退的码率代价未实测（仅块占比 24.2% 与既有 RGB COPY_UP 规则作定性/先验），不能据此宣称超宽回退无损。
- **规范状态**：QNC1 为第九轮设计草案，未冻结；`header_crc`+全流 CRC 的双校验、65536 维度上限、layout/syntax 编号待 lead/复核确认；c99ref 的 923 行核心（超 800 行 123）与 800 行预算冲突仍待 lead 决策，本报告只给出“容器层单列”的建议。
