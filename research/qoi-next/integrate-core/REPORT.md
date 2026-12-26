# QOI Next 第六轮 integrate-core：canonical flags 与 geometry/AVX2 集成

本报告对应共享任务 **task-27**（timeline `tree-e50939474661d410`）。工作目录为 `feat-qoi-next` worktree；未修改范围外目录，未执行 git add/commit/stage。

## 结论摘要

- **canonical 版本化帧头/flags 完成**：新 magic `QNXC` + version 1 + 32 B 固定头；`layout`/`alpha` 显式编码布局，`flags` bit31 为 canonical 标记，bits0..4 为 tier_mask（合法仅 `2_4`/`2_3_4`/`2_4_5`/`2_3_4_5`/`full` 五个），dict/alpha_coding/shared/slice 位保留且必须为 0。旧 `QNXT` 流返回 `DEC_ERR_LEGACY(12)`；旧实验 flags（4/5/6、0x404–0x406、0x805、0xC05、0x5C04/0x7C04/0xDC04/0xFC04/0x1FC04）在 canonical 头下返回 `DEC_ERR_FORMAT`，**不做猜测映射**。详见 [CANONICAL_FLAGS.md](CANONICAL_FLAGS.md) 与 [qn_canonical.hpp](qn_canonical.hpp)。
- **几何/AVX2 合并完成**：[qn_core_decode.hpp](qn_core_decode.hpp) 以 isa-opt `opt_avx2` 解码器（constexpr LUT、按组 tag 计数、pshufb broadcast、可选 NT）为基线，合入 geometry 任意宽高 420 快路径（内联完整组、末条带 tail group、奇数末行单行、原标量通用回退）；[qn_core_encode.hpp](qn_core_encode.hpp) 使用 lean-hot 编码器，仅改写 canonical 头，payload 与 lean-hot 逐字节相同。
- **正确性**：四个构建变体（默认 `-O2 -mavx2`、仅标量 `QN_LEAN_NO_SIMD`、强制通用 `QN_CORE_FORCE_GENERAL=1`、NT `QN_ISA_NT=1`）各 **1,254,636 checks / 0 failures**。覆盖任意几何（含 3840×2401、3839×2400、3841×2400、2736×1539、6400×4000、1200×800 等）、小尺寸穷举、标量/SIMD 交叉、与未改动 lean-hot/geometry/isa-opt 参考对拍、截断/容量/禁用与未知标签/旧 flags 拒绝、完整档位 DIFF3/5/6 不可冒充精简档。
- **性能（25 样本×3 轮，CPU1；正式轮 loadavg 5.15–6.26，低负载偶数复测 loadavg 起止 1.95–2.04，空闲复测 loadavg 0.82–1.08）**：
  - 奇数尺寸 + syn_chart 1200×800：integrated 相对 `opt_avx2`（无几何）**3.12–7.02×**（中位 5.49×），相对 `geometry`（无 AVX2）**1.09–1.32×**（中位 1.25×）；instr/B 分别降至 0.11–0.24× / 0.68–0.76×。
  - 偶数 1024² 与真实 4K：integrated 与 `opt_avx2` **动态指令/B 逐项相同（比 0.999–1.001）**。正式高负载轮（loadavg 5.15–6.26）配对速度比中位 gen1024 0.961、real4k 0.945；低负载 3 轮复测（loadavg 起止 1.95–2.04，§5.2b）gen1024 中位 0.995、real4k 0.972；**空闲 3 轮复测（loadavg 起止 0.82–1.08，§5.2c）gen1024 中位 0.951（0.891–1.115）、real4k 中位 0.957（0.952–0.961）——回退确认仍在**：`gen/gradient/nv12` 0.891×、`gen/photo/i420` 0.926×、`gen/ui/nv12` 0.921×、`gen/ui/i420` 0.926×、`real/win_img0/nv12` 0.952×、`real/win_img28/nv12` 0.957× / `i420` 0.961×、`gen/noise/nv12` 0.976×、`gen/photo/nv12` 0.979×（按场景三轮中位比）；`gen/gradient/i420` 1.102× 与 `gen/noise/i420` 1.116× 反而更快。cycles/B 中位：上述偏慢场景高 1.03–1.15×，gradient/i420 0.88×、noise/i420 0.925×；指令数、分支数、branch-miss/B 逐项相同。定位为合并后偶数快路径的代码生成/布局微架构效应，未在本轮消除，列为遗留回归。
  - 相对 geometry（无 AVX2）：按场景三轮中位比，gen1024 0.983–1.260×（中位 1.147×，ui 两条偶数流个别轮次 ≈0.97–1.00）、real4k 1.154–1.210×（中位 1.184×）、奇数 1.086–1.317×（中位 1.249×）、syn_chart 1.205–1.315×（中位 1.26×）；instr/B 0.676–0.816×。
- **遗留**：alpha=1（RGBA32/YUVA420P/NV12A）在 canonical 头合法，但本轮 core 解码返回 `DEC_ERR_UNSUPPORTED`，由 integrate-alpha（task-28）实现；无字典/共享组/多 Slice；偶数快路径相对 opt_avx2 的微架构回退待后续（单独函数/单独 TU 或复用原实现布局）。

## 1. 产出文件

| 文件 | 内容 |
|---|---|
| [CANONICAL_FLAGS.md](CANONICAL_FLAGS.md) | canonical 帧头/flags/标签集合/total_tags/错误优先级/旧 flags 拒绝表/给 integrate-alpha 的接口 |
| [qn_canonical.hpp](qn_canonical.hpp) | canonical 常量、`Header`、`parse_header`/`build_header`、`policy_mask`/`tier_mask_allowed`/`tag_allowed`、`expected_full_tags`/`raw_bytes_for`/`encode_bound`（含 alpha=1 公式）、`legacy_flags_origin` |
| [qn_core_decode.hpp](qn_core_decode.hpp) | canonical 解码器：`decode_frame(src,n,dst,dn,unpack)` 从头部取 layout/尺寸/tier_mask；`decode_rgb24`/`decode_i420`/`decode_nv12`（layout 不匹配 FORMAT、alpha=1 UNSUPPORTED） |
| [qn_core_encode.hpp](qn_core_encode.hpp) | canonical 编码器：`encode_frame(layout,src,W,H,dst,cap,&n,policy)`，lean-hot 块编码 |
| [core_test.cpp](core_test.cpp)、[ref_geom_tu.cpp](ref_geom_tu.cpp)、[ref_isa_tu.cpp](ref_isa_tu.cpp)、[ref_hot_tu.cpp](ref_hot_tu.cpp) | 正确性套件（默认/标量/强制通用/NT）与未改动参考解码/编码 TU |
| [core_bench.cpp](core_bench.cpp) | 同进程三路配对微基准：integrated（canonical） vs opt_avx2（isa-opt，无几何） vs geometry（无 AVX2）；逐样本校验 |
| [build.sh](build.sh)、[run_tests.sh](run_tests.sh)、[run_bench.sh](run_bench.sh)、[run_all.sh](run_all.sh)、[summarize.py](summarize.py) | 构建、测试、基准、汇总脚本 |
| [results/](results/) | test_summary*.json、round{1,2,3}.json/log、smoke.json/log、quiet_even_round*.json、quiet_idle_round{1,2,3}.json/log、quiet_lowload_round{1,2,3}.json/log、TABLES.md、QUIET_EVEN_TABLES.md、bench_rows.csv、paired_rows.csv、paired_summary.csv、group_summary.csv、summary.json、quiet_even/、quiet_lowload/、quiet_idle/（各含 TABLES.md、summary.json、CSV） |

## 2. canonical 规范要点（详见 CANONICAL_FLAGS.md）

32 字节小端头：`magic QNXC`(0..3)、`version=1`(4)、`layout`(5：0 RGB / 1 I420 / 2 NV12)、`model`(6：0/1 必须与 layout 一致)、`alpha`(7：0/1)、`width` u32(8)、`height` u32(12)、`flags` u32(16)、`reserved0=0`(20)、`total_tags` u32(24)、`reserved1=0`(28)。

`flags = 0x80000000 | tier_mask`：bit31 canonical 标记；bits0..4 tier_mask（合法 `0x05` {2,4}、`0x07` {2,3,4}、`0x0D` {2,4,5}、`0x0F` {2,3,4,5}、`0x1F` full）；bits5..7 reserved=0；bits8..11 dict_mode=0（保留）；bits12..15 alpha_coding=0（保留，全分辨率 A 由 byte7 选择）；bits16..19 shared_mode=0（保留共享组语法）；bits20..23 slice_mode=0（保留）；bits24..30 reserved=0。合法 flags 仅 `0x80000005/07/0D/0F/1F`。

标签集合由 tier_mask 唯一决定：RUN 0x00、DIFF2 0x01、DIFF4 0x02、RAW 0x03 恒合法；DIFF3 0x06 需 mask&0x02；DIFF5 0x07 需 mask&0x08；DIFF6 0x08 需 mask&0x10；INDEX 0x40..0x7F 与其余未定义值恒非法（canonical v1 无字典）。

`total_tags = expected_full_tags(layout, alpha, W, H)`：RGB 为 `H*(W/16)*(alpha?4:3)`；420 逐 32×2 组统计完整 16 样本块（上/下排 Y、U/V 各一块、alpha=1 时 A 平面按 Y 同条件再计一遍）；短尾（<16）与缺失下排不计。解码器消费完 payload 后才比较 total_tags（先 TRAILING 后 CORRUPT，与旧实验一致）；`parse_header` 不提前比较。

错误顺序：空指针→ARGUMENT；n<32→TRUNCATED；magic `QNXT`→**LEGACY(12)**；其它错 magic→MAGIC；version≠1→VERSION；flags 非法→FORMAT；layout/model/alpha 非法→FORMAT；宽高 0/>0x7FFFFFFF→DIMENSION；reserved 非零→CORRUPT；此后 alpha=1→UNSUPPORTED、dst 空→ARGUMENT、容量不足→CAPACITY。`qn_canonical.hpp` 的 `Header` 不再携带 O(groups) 计算的 expected_tags（早期实现每次 parse 重算，三处 parse 使 4K 解码多出约 1M 指令导致假回退；已移除，`expected_full_tags` 只在编码/测试显式调用）。

alpha=1 的 canonical 头（RGBA32 / YUVA420P / NV12A）已在 `qn_canonical.hpp` 中定义并给出公式与 `build_header(dst,layout,alpha,W,H,tier_mask)`，便于 integrate-alpha 直接 include/复制；本轮 core 解码对 alpha=1 返回 `DEC_ERR_UNSUPPORTED`（已向 integrate-alpha 发同一份说明）。

## 3. 解码器/编码器集成

- **解码器**：`qn_core_decode.hpp` 由 `isa-opt/qn_isa_decode.hpp` 复制并改造：`TAG_*`/`Policy`/`Layout`/`Status` 改用 `qncanon`；`parse_header<MASK>(src,n,layout,&W,&H,...)` 调用 `qncanon::parse_header` 并校验 layout、alpha=0、tier_mask 与本模板一致；公共 API 由头部推导 layout/尺寸/tier_mask（不再有 policy 参数），`decode_frame` 按 tier_mask 分发到五个模板，再调用 `detail::decode_420_impl<NV12,MASK>` / `decode_rgb24_impl<MASK>`。
- **合入 geometry**：保留 isa-opt 原偶数快路径（W%32==0 && H 偶）与全部 ISA 优化（constexpr LUT、GUARD、pshufb `bcast_last`、`store_block<NT>`、QN_ISA_DISPATCH）；将 geometry 的通用 420 SIMD 路径改写为带 `NT` 模板参数的 `decode_group_row0_simd`、`tail_group_guard_bytes`、`decode_tail_group_simd`、`decode_420_general_simd`；tag 计数按 isa-opt 的按组计数约定（完整组 +6，奇数末行完整组 +4，tail group 按其中完整块数在组结束加，短尾不计），最终仍由 `tags == total_tags` 校验。`QN_CORE_FORCE_GENERAL=1` 可强制偶数几何走通用路径用于对拍。NT 在通用路径只在 `W%32==0` 且输出 16B 对齐且帧 ≥8 MiB 时启用（保证所有块存储对齐；W%32≠0 用普通 store）。
- **编码器**：`qn_core_encode.hpp` 复制 lean-hot 编码器，namespace 改 `qncore`，`enc_write_header` 改调 `qncanon::build_header(dst,layout,0,W,H,MASK)`；`encode_bound` 用 canonical 版本；其余分类逻辑不变。测试证明 canonical 流与 hot 参考流仅 32 B 头不同（重标头后整条相等），payload 逐字节相同；把旧 hot 编码流仅改写 32 B canonical 头即可被本解码器（标量/SIMD）还原。
- **SIMD/标量路径**：alpha=0 的 RGB24 与 420（所有宽高）在 `UNPACK_SIMD` 下走 SIMD（偶数快路径或通用 SIMD）；`QN_LEAN_NO_SIMD` 编译时全部走标量；每块边界不足 17 B 时回退标量块解码。alpha=1 不支持。

## 4. 正确性验证

四个构建变体各运行完整套件（`run_all.sh` / `run_tests.sh`），结果均为 `checks=1,254,636 failures=0`：

| 变体 | 编译 | checks | failures | 日志/摘要 |
|---|---|---:|---:|---|
| default | `-O2 -mavx2`（canonical + SIMD，opt_avx2） | 1,254,636 | 0 | results/test_summary.json / test.log |
| scalar | `-O2 -DQN_LEAN_NO_SIMD` | 1,254,636 | 0 | results/test_scalar_summary.json / test_scalar.log |
| general | `-O2 -mavx2 -DQN_CORE_FORCE_GENERAL=1` | 1,254,636 | 0 | results/test_general_summary.json / test_general.log |
| nt | `-O2 -mavx2 -DQN_ISA_NT=1 -DQN_ISA_NT_MIN_BYTES=0` | 1,254,636 | 0 | results/test_nt_summary.json / test_nt.log |

覆盖（每个变体相同；summary.json coverage）：

- `main_streams=1590`、`main_decodes=3180`：26 个尺寸（1×1、1×2、2×1、3×3、7×5、15×3、16×1、17×2、23×4、31×5、32×1、33×3、40×5、47×9、48×2、56×4、63×17、64×3、1200×800、891×800、2736×1539、3839×2400、3840×2401、3841×2400、6400×4000、3840×2400）× 全部 3 布局 × 全部 5 档位；小尺寸用 5 种图案，heavy（>300k px）用 mixed/full 两种；每流校验 canonical 头字段/flags/保留位、编码边界与哨兵、`expected_full_tags`、扫描器全量 tag 计数与消耗、`encode_bound`。
- `sweep_streams=7040`、`sweep_decodes=14080`：I420/NV12 宽高 1..24（24×24×2×5）+ RGB24 宽高 1..16（16×16×5），mixed 图案、全部 5 档位；每流编码→头校验→scan→integrated SIMD/标量解码==原样本，并与 geometry/isa-opt 参考解码器对拍。
- `trunc_cuts=266927`、`trunc_decodes=533854`：严格前缀截断；n≤600 的全部前缀逐点，较大流抽样首 41 B/尾部/等距切点；每个切点 SIMD 与标量都非 OK 且状态一致、输出前后 64 B guard 未被改写；tiny sweep 中 W,H≤8 的全部前缀逐点。
- `corrupt_mut=10812`、`disabled_tag_mutations=2052`：首位/中部/末位 tag 位置替换为所有恒非法字节（0x04、0x05、0x09、0x3F、0x40、0x41、0x7F、0x80、0xFF）以及当前档位禁用的 DIFF3/DIFF5/DIFF6 字节；全部要求 CORRUPT 且标量/SIMD 状态一致、guard 完好。
- `tag_swaps=1584`：在首个 tag 位置替换成当前 tier_mask 允许的其他标签（含不同负载长度的 RAW/DIFF2/DIFF4/DIFF5 等），比较标量/SIMD 状态与输出字节一致，并与 geometry 参考解码器 parity。
- `mask_swap_ok=30309`、`mask_swap_reject=4211`：对每条流把 flags 改成其它合法 tier_mask；若流中所有实际出现的 tag 都允许→成功且还原原样本（超集解码）；否则必须 CORRUPT（两条解码路径），覆盖 `{2,4}`/`{2,4,5}`/`{2,3,4}`/`{2,3,4,5}`/full 之间的全部 4 个其它档位。
- `full_streams=30`，full 档位流中实际出现 DIFF3 标签 `6,403,536` 个、DIFF5 `3,201,781` 个、DIFF6 `9,605,328` 个（均为全 5 档位、多布局多尺寸的累计计数）；对含 DIFF3/DIFF5/DIFF6 的流，把 flags 改为禁用相应标签的精简档位后，在首/末出现位置均必须 CORRUPT（显式 masquerade 检查），杜绝完整档位冒充精简档。
- `header_mutations=101`：header/parse 单测覆盖 32 B 头内所有字段（magic、version、layout、model、alpha、宽高边界、reserved0/1、每个保留 flag 位、所有非法 tier_mask、所有旧 flags 值），以及构建参数非法；`legacy_streams=15`：未改动 lean-hot 编码器产出的旧流全部 LEGACY 拒绝，仅改写 32 B canonical 头后即可双向还原；`alpha_headers=15`：alpha=1 头在 3 布局×5 档位下解析/公式正确且 core 解码返回 UNSUPPORTED。
- 标量/SIMD 交叉：每条有效流默认同时用 `UNPACK_SIMD` 与 `UNPACK_SCALAR` 解码并逐字节比较原样本、检查 guard；强制通用路径构建把偶数几何也送入通用 SIMD 路径，同样的 1,254,636 项全部通过（证明偶数新旧路径 parity）；仅标量与 NT 构建同样全过。

与原覆盖对比：第五轮 isa-opt x86 各变体 33,250 checks、geometry 645,627 checks；本轮单一 canonical 套件 1,254,636 checks（约 1.95× geometry、1.85× 两者之和），并且把「标量/SIMD 交叉 + 全 5 档位 + 旧 flags 拒绝 + 完整档位不可冒充 + 标量/几何/ISA 参考三路对拍」放在同一构建内。原套件针对旧 flags/policy 参数 API，新 API 下不能原样复用；旧实现以 `ref_*_tu` 保留为参考对拍对象。

## 5. 性能（同程序、CPU1、{2,4,5}、SIMD 解码）

环境：Intel Core i9-9900K @3.60GHz（WSL2，16 可见 CPU），g++ 16.2.1 20260810，`-O2 -mavx2 -std=c++14 -DNDEBUG`；`tsc_ghz=3.60`；perf_event_open 可用且未 multiplex。三路解码同一 `{2,4,5}` payload（仅 32 B 头不同）：integrated 读 canonical `QNXC` 头；opt_avx2（isa-opt，`-O2 -mavx2`，无通用几何）与 geometry（SSE2 默认构建，无 AVX2）读由同一流改写的旧 `QNXT` 头；每个 warmup/计时样本都 memcmp 校验输出==原帧。`instr/B`、`branches/B`、`branch miss/B` 以 raw 帧输入字节归一。

正式轮：**25 样本 × 3 轮**，CPU1 绑核，先 smoke（3 样本×1 轮，round=0）。正式各轮 loadavg：R1 5.31→5.29，R2 5.29→5.15，R3 5.15→5.19（机器同时运行其他工作流，非严格安静）。另做三次 focused 偶数复测：中载专项（loadavg 4.42–4.74，§5.2）、低负载复测（loadavg 起止 1.95–2.04，1 分钟均值约 1.5；仍有其他工作流的 cc1plus / headerless_bench 进程，§5.2b）与**空闲复测**（loadavg 起止 0.82–1.08，空闲窗口无其它吃 CPU 进程，§5.2c）。

### 5.1 逐场景（三轮；MP/s 为轮中位数；比值为同轮 paired integrated/base）

## rounds
- R1: loadavg 5.31 6.26 5.88 4/753 38680 -> 5.29 6.19 5.87 4/747 38760, cpu=1, samples=25
- R2: loadavg 5.29 6.19 5.87 4/747 38763 -> 5.15 6.10 5.84 5/744 38795, cpu=1, samples=25
- R3: loadavg 5.15 6.10 5.84 5/744 38798 -> 5.19 6.04 5.83 4/743 38822, cpu=1, samples=25

## per-scenario (MP/s per round | paired speed ratio integrated/base per round | instr/B)
| id | bpp | integrated MP/s | opt_avx2 MP/s | geometry MP/s | vs opt_avx2 | vs geometry | instr int/opt/geo | >=2G |
|---|---:|---|---|---|---|---|---|---:|
| corpus/real_paper_grey_oddw/i420 | 3.2679 | 1927 / 2325 / 2245 | 330 / 371 / 364 | 1704 / 1843 / 1963 | 5.836 / 6.260 / 6.168 | 1.131 / 1.261 / 1.144 | 1.92/1.92/1.92 / 15.33/15.33/15.33 / 2.77/2.77/2.77 | 2/3 |
| corpus/real_paper_grey_oddw/nv12 | 3.2679 | 2130 / 2598 / 2348 | 304 / 359 / 341 | 1696 / 2009 / 1845 | 7.018 / 7.245 / 6.889 | 1.256 / 1.293 / 1.272 | 1.93/1.93/1.93 / 16.50/16.50/16.50 / 2.85/2.85/2.85 | 3/3 |
| corpus/real_ribbon_oddh/i420 | 3.2873 | 2214 / 2320 / 2646 | 505 / 558 / 554 | 1983 / 2206 / 2141 | 4.380 / 4.154 / 4.781 | 1.116 / 1.051 / 1.236 | 1.39/1.39/1.39 / 8.22/8.22/8.22 / 1.92/1.92/1.92 | 3/3 |
| corpus/real_ribbon_oddh/nv12 | 3.2873 | 2335 / 2513 / 2409 | 484 / 506 / 550 | 1947 / 1982 / 2163 | 4.823 / 4.962 / 4.378 | 1.199 / 1.268 / 1.113 | 1.41/1.41/1.41 / 9.39/9.39/9.39 / 1.97/1.97/1.97 | 3/3 |
| corpus/real_ribbon_oddw/i420 | 3.8471 | 1826 / 1635 / 1927 | 371 / 335 / 410 | 1645 / 1528 / 1774 | 4.919 / 4.880 / 4.702 | 1.110 / 1.071 / 1.086 | 1.66/1.66/1.66 / 12.06/12.06/12.06 / 2.35/2.35/2.35 | 0/3 |
| corpus/real_ribbon_oddw/nv12 | 3.8471 | 1829 / 2038 / 1899 | 362 / 390 / 387 | 1522 / 1599 / 1480 | 5.054 / 5.221 / 4.911 | 1.202 / 1.274 / 1.283 | 1.68/1.68/1.68 / 13.22/13.22/13.22 / 2.41/2.41/2.41 | 1/3 |
| corpus/real_shot_game_character/i420 | 3.2199 | 2695 / 2844 / 2743 | 739 / 1116 / 833 | 2139 / 2279 / 2612 | 3.648 / 2.549 / 3.294 | 1.260 / 1.248 / 1.050 | 1.17/1.17/1.17 / 5.34/5.34/5.34 / 1.59/1.59/1.59 | 3/3 |
| corpus/real_shot_game_character/nv12 | 3.2199 | 2494 / 2752 / 3020 | 623 / 756 / 879 | 1925 / 2203 / 2585 | 4.000 / 3.639 / 3.435 | 1.295 / 1.249 / 1.168 | 1.19/1.19/1.19 / 6.51/6.51/6.51 / 1.68/1.68/1.68 | 3/3 |
| corpus/real_silk_dark/i420 | 4.9566 | 1918 / 1619 / 1966 | 285 / 272 / 345 | 1511 / 1369 / 1557 | 6.722 / 5.944 / 5.702 | 1.270 / 1.183 / 1.263 | 2.13/2.13/2.13 / 18.18/18.18/18.18 / 3.06/3.06/3.06 | 0/3 |
| corpus/real_silk_dark/nv12 | 4.9566 | 1985 / 1561 / 1884 | 295 / 228 / 324 | 1404 / 1185 / 1478 | 6.728 / 6.838 / 5.812 | 1.413 / 1.317 / 1.274 | 2.15/2.15/2.15 / 19.35/19.35/19.35 / 3.14/3.14/3.14 | 0/3 |
| corpus/real_silk_light/i420 | 3.0532 | 1789 / 1860 / 1989 | 302 / 309 / 350 | 1550 / 1565 / 1797 | 5.929 / 6.015 / 5.674 | 1.154 / 1.188 / 1.107 | 1.98/1.98/1.98 / 15.49/15.49/15.49 / 2.86/2.86/2.86 | 0/3 |
| corpus/real_silk_light/nv12 | 3.0532 | 1928 / 2033 / 2551 | 275 / 329 / 371 | 1455 / 1600 / 2048 | 7.016 / 6.172 / 6.869 | 1.325 / 1.270 / 1.246 | 2.00/2.00/2.00 / 16.65/16.65/16.65 / 2.96/2.96/2.96 | 2/3 |
| corpus/syn_chart_vector/i420 | 3.4181 | 3155 / 3329 / 2803 | 975 / 1067 / 944 | 2568 / 2963 / 2327 | 3.235 / 3.119 / 2.968 | 1.229 / 1.123 / 1.205 | 1.19/1.19/1.19 / 4.93/4.93/4.93 / 1.58/1.58/1.58 | 3/3 |
| corpus/syn_chart_vector/nv12 | 3.4181 | 4272 / 3233 / 2732 | 987 / 772 / 791 | 3127 / 2460 / 2235 | 4.330 / 4.187 / 3.454 | 1.366 / 1.315 / 1.223 | 1.20/1.20/1.20 / 6.09/6.09/6.09 / 1.64/1.64/1.64 | 3/3 |
| gen/gradient/i420 | 2.9619 | 4587 / 2847 / 2833 | 4071 / 2995 / 2896 | 3538 / 2259 / 2585 | 1.127 / 0.951 / 0.978 | 1.297 / 1.260 / 1.096 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.77/2.77/2.77 | 3/3 |
| gen/gradient/nv12 | 2.9619 | 3809 / 2492 / 2519 | 4166 / 2996 / 2885 | 3043 / 2198 / 2351 | 0.914 / 0.832 / 0.873 | 1.252 / 1.134 / 1.072 | 1.97/1.97/1.97 / 1.97/1.97/1.97 / 2.81/2.81/2.81 | 3/3 |
| gen/noise/i420 | 12.7502 | 2938 / 2984 / 3019 | 2656 / 2682 / 2757 | 2752 / 2671 / 2693 | 1.106 / 1.113 / 1.095 | 1.068 / 1.117 / 1.121 | 1.18/1.18/1.18 / 1.18/1.18/1.18 / 1.50/1.50/1.50 | 3/3 |
| gen/noise/nv12 | 12.7502 | 3693 / 2700 / 3017 | 4063 / 3100 / 3225 | 4033 / 2746 / 2716 | 0.909 / 0.871 / 0.935 | 0.916 / 0.983 / 1.111 | 1.22/1.22/1.22 / 1.22/1.22/1.22 / 1.55/1.55/1.55 | 3/3 |
| gen/photo/i420 | 6.9324 | 3147 / 3002 / 2392 | 3124 / 3005 / 2479 | 2739 / 2136 / 1980 | 1.007 / 0.999 / 0.965 | 1.149 / 1.405 / 1.208 | 1.81/1.81/1.81 / 1.81/1.81/1.81 / 2.48/2.48/2.48 | 3/3 |
| gen/photo/nv12 | 6.9324 | 2368 / 2398 / 2276 | 2461 / 2635 / 2479 | 1866 / 1916 / 1883 | 0.962 / 0.910 / 0.918 | 1.269 / 1.252 / 1.209 | 1.84/1.84/1.84 / 1.84/1.84/1.84 / 2.54/2.54/2.54 | 3/3 |
| gen/ui/i420 | 2.2191 | 4601 / 4786 / 4283 | 4797 / 4962 / 4324 | 4734 / 4230 / 3865 | 0.959 / 0.964 / 0.991 | 0.972 / 1.131 / 1.108 | 0.90/0.90/0.90 / 0.90/0.90/0.90 / 1.11/1.11/1.11 | 3/3 |
| gen/ui/nv12 | 2.2191 | 5350 / 4591 / 3777 | 5589 / 4296 / 4360 | 4609 / 3807 / 3794 | 0.957 / 1.069 / 0.866 | 1.161 / 1.206 / 0.996 | 0.94/0.94/0.94 / 0.94/0.94/0.94 / 1.16/1.16/1.16 | 3/3 |
| real/win_img0/nv12 | 3.8684 | 1742 / 1751 / 2135 | 2010 / 1923 / 1891 | 1564 / 1518 / 1580 | 0.867 / 0.911 / 1.129 | 1.114 / 1.154 / 1.351 | 2.08/2.08/2.08 / 2.08/2.08/2.08 / 2.97/2.97/2.97 | 1/3 |
| real/win_img28/i420 | 5.2580 | 1526 / 1891 / 1904 | 1615 / 2007 / 1892 | 1248 / 1598 / 1671 | 0.945 / 0.942 / 1.006 | 1.223 / 1.184 / 1.139 | 1.89/1.89/1.89 / 1.89/1.89/1.89 / 2.64/2.64/2.64 | 0/3 |
| real/win_img28/nv12 | 5.2580 | 1573 / 1927 / 1946 | 1572 / 1996 / 1795 | 1300 / 1653 / 1519 | 1.001 / 0.966 / 1.084 | 1.210 / 1.166 / 1.281 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.69/2.69/2.69 | 0/3 |

## group weighted MP/s
| group | layout | integrated | opt_avx2 | geometry |
|---|---|---|---|---|
| gen1024 | i420 | 3658.0 / 3256.2 / 2994.6 | 3476.1 / 3222.9 / 2979.1 | 3272.5 / 2628.8 / 2628.2 |
| gen1024 | nv12 | 3500.8 / 2843.8 / 2792.1 | 3733.2 / 3152.9 / 3102.5 | 3008.6 / 2494.1 / 2518.3 |
| odd | i420 | 1955.6 / 1968.4 / 2177.8 | 365.4 / 373.3 / 410.8 | 1710.9 / 1727.7 / 1884.7 |
| odd | nv12 | 2054.5 / 2193.9 / 2198.9 | 348.3 / 369.0 / 396.5 | 1635.8 / 1710.2 / 1780.3 |
| real4k | i420 | 1526.4 / 1890.8 / 1903.6 | 1614.6 / 2007.2 / 1891.5 | 1248.1 / 1597.5 / 1670.9 |
| real4k | nv12 | 1653.1 / 1835.0 / 2035.9 | 1764.1 / 1958.8 / 1842.1 | 1419.5 / 1582.3 / 1549.1 |
| syn_chart | i420 | 3154.8 / 3328.7 / 2802.9 | 975.1 / 1067.3 / 944.3 | 2567.5 / 2963.0 / 2326.7 |
| syn_chart | nv12 | 4272.4 / 3233.4 / 2731.9 | 986.7 / 772.2 / 790.9 | 3127.0 / 2459.6 / 2234.6 |

### 5.2 中载专项偶数几何复测（loadavg 4.42–4.74，仍非严格安静；`gen/` + `real/` 11 个偶数场景，25×3）

为核查偶数快路径相对 opt_avx2 的回退，专跑 `--items 'gen/,real/'` 三轮（结果在 `results/quiet_even_round{1,2,3}.json` 与 `results/quiet_even/summary.json`）：

## rounds
- R1: loadavg 4.42 5.58 5.68 4/746 39140 -> 4.54 5.58 5.68 4/742 39168, cpu=1, samples=25
- R2: loadavg 4.54 5.58 5.68 4/746 39175 -> 4.69 5.58 5.68 3/743 39191, cpu=1, samples=25
- R3: loadavg 4.69 5.58 5.68 4/743 39194 -> 4.74 5.56 5.67 4/742 39214, cpu=1, samples=25

## per-scenario (MP/s per round | paired speed ratio integrated/base per round | instr/B)
| id | bpp | integrated MP/s | opt_avx2 MP/s | geometry MP/s | vs opt_avx2 | vs geometry | instr int/opt/geo | >=2G |
|---|---:|---|---|---|---|---|---|---:|
| gen/gradient/i420 | 2.9619 | 2987 / 2942 / 2745 | 2687 / 2357 / 2566 | 2120 / 2185 / 2230 | 1.112 / 1.248 / 1.070 | 1.409 / 1.347 / 1.231 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.77/2.77/2.77 | 3/3 |
| gen/gradient/nv12 | 2.9619 | 2507 / 2878 / 2612 | 2819 / 3358 / 2939 | 2340 / 2390 / 2209 | 0.889 / 0.857 / 0.889 | 1.071 / 1.204 / 1.182 | 1.97/1.97/1.97 / 1.97/1.97/1.97 / 2.81/2.81/2.81 | 3/3 |
| gen/noise/i420 | 12.7502 | 2790 / 3241 / 3080 | 2844 / 3146 / 2754 | 2627 / 2950 / 3092 | 0.981 / 1.030 / 1.118 | 1.062 / 1.099 / 0.996 | 1.18/1.18/1.18 / 1.18/1.18/1.18 / 1.50/1.50/1.50 | 3/3 |
| gen/noise/nv12 | 12.7502 | 2943 / 3055 / 2558 | 3402 / 3050 / 2934 | 2875 / 2965 / 2595 | 0.865 / 1.002 / 0.872 | 1.024 / 1.031 / 0.985 | 1.22/1.22/1.22 / 1.22/1.22/1.22 / 1.55/1.55/1.55 | 3/3 |
| gen/photo/i420 | 6.9324 | 2627 / 2836 / 2456 | 2881 / 3031 / 2353 | 2234 / 2182 / 1977 | 0.912 / 0.936 / 1.044 | 1.176 / 1.300 / 1.243 | 1.81/1.81/1.81 / 1.81/1.81/1.81 / 2.48/2.48/2.48 | 3/3 |
| gen/photo/nv12 | 6.9324 | 2364 / 2406 / 2524 | 2513 / 2338 / 3216 | 1986 / 1938 / 2306 | 0.941 / 1.029 / 0.785 | 1.190 / 1.241 / 1.094 | 1.84/1.84/1.84 / 1.84/1.84/1.84 / 2.54/2.54/2.54 | 3/3 |
| gen/ui/i420 | 2.2191 | 4951 / 4634 / 4472 | 5504 / 4773 / 4317 | 4751 / 5453 / 3949 | 0.899 / 0.971 / 1.036 | 1.042 / 0.850 / 1.132 | 0.90/0.90/0.90 / 0.90/0.90/0.90 / 1.11/1.11/1.11 | 3/3 |
| gen/ui/nv12 | 2.2191 | 3842 / 3881 / 4355 | 4907 / 4830 / 4879 | 4078 / 4315 / 4579 | 0.783 / 0.803 / 0.892 | 0.942 / 0.899 / 0.951 | 0.94/0.94/0.94 / 0.94/0.94/0.94 / 1.16/1.16/1.16 | 3/3 |
| real/win_img0/nv12 | 3.8684 | 1925 / 1851 / 1738 | 2146 / 2038 / 1934 | 1658 / 1661 / 1393 | 0.897 / 0.908 / 0.899 | 1.161 / 1.114 / 1.248 | 2.08/2.08/2.08 / 2.08/2.08/2.08 / 2.97/2.97/2.97 | 0/3 |
| real/win_img28/i420 | 5.2580 | 1816 / 1385 / 1856 | 1624 / 1612 / 1706 | 1460 / 1392 / 1533 | 1.118 / 0.859 / 1.088 | 1.244 / 0.995 / 1.211 | 1.89/1.89/1.89 / 1.89/1.89/1.89 / 2.64/2.64/2.64 | 0/3 |
| real/win_img28/nv12 | 5.2580 | 1702 / 1824 / 2055 | 1728 / 1794 / 1860 | 1448 / 1499 / 1529 | 0.985 / 1.017 / 1.105 | 1.175 / 1.217 / 1.345 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.69/2.69/2.69 | 1/3 |

## group weighted MP/s
| group | layout | integrated | opt_avx2 | geometry |
|---|---|---|---|---|
| gen1024 | i420 | 3135.5 / 3287.3 / 3031.0 | 3193.7 / 3121.2 / 2837.8 | 2648.1 / 2780.6 / 2612.8 |
| gen1024 | nv12 | 2813.1 / 2967.1 / 2857.5 | 3199.1 / 3173.7 / 3341.5 | 2624.9 / 2660.7 / 2684.7 |
| real4k | i420 | 1816.3 / 1384.8 / 1856.3 | 1624.1 / 1611.5 / 1705.9 | 1460.3 / 1391.8 / 1532.9 |
| real4k | nv12 | 1806.6 / 1837.3 / 1883.4 | 1914.4 / 1908.1 / 1896.1 | 1546.1 / 1575.9 / 1457.5 |

### 5.2b 低负载偶数复测（loadavg 起止 1.95–2.04；`gen/` + `real/` 11 个偶数场景，25×3，CPU1）

在 loadavg 降至约 2 时用现有二进制重跑（结果 `results/quiet_lowload_round{1,2,3}.json`/`.log`，汇总 `results/quiet_lowload/`：`TABLES.md`、`summary.json`、`bench_rows.csv`、`paired_rows.csv`、`paired_summary.csv`、`group_summary.csv`）。复测期间 WSL 中仍有少量其它进程（integrate-alpha 的 cc1plus 编译、headerless_bench 绑 CPU2），因此并非 loadavg≈0.5 的完全空载，但 CPU1 无同核重负载。三轮起止 loadavg：R1 1.96→2.04、R2 2.04→1.95、R3 1.95→1.96（1 分钟均值 1.50–1.54）。

## rounds
- R1: loadavg 1.96 1.50 2.77 2/735 43106 -> 2.04 1.54 2.77 2/731 43154, cpu=1, samples=25
- R2: loadavg 2.04 1.54 2.77 3/731 43158 -> 1.95 1.53 2.76 2/750 43208, cpu=1, samples=25
- R3: loadavg 1.95 1.53 2.76 1/734 43212 -> 1.96 1.54 2.75 1/731 43224, cpu=1, samples=25

## per-scenario (MP/s per round | paired speed ratio integrated/base per round | instr/B)
| id | bpp | integrated MP/s | opt_avx2 MP/s | geometry MP/s | vs opt_avx2 | vs geometry | instr int/opt/geo | >=2G |
|---|---:|---|---|---|---|---|---|---:|
| gen/gradient/i420 | 2.9619 | 4607 / 3209 / 2910 | 4278 / 3139 / 2586 | 3593 / 2460 / 2255 | 1.077 / 1.022 / 1.125 | 1.282 / 1.304 / 1.291 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.77/2.77/2.77 | 3/3 |
| gen/gradient/nv12 | 2.9619 | 4148 / 2437 / 3419 | 4011 / 2714 / 4290 | 3546 / 2340 / 3352 | 1.034 / 0.898 / 0.797 | 1.170 / 1.042 / 1.020 | 1.97/1.97/1.97 / 1.97/1.97/1.97 / 2.81/2.81/2.81 | 3/3 |
| gen/noise/i420 | 12.7502 | 4282 / 4419 / 2765 | 4386 / 3979 / 2210 | 4067 / 4313 / 2444 | 0.976 / 1.110 / 1.251 | 1.053 / 1.024 / 1.131 | 1.18/1.18/1.18 / 1.18/1.18/1.18 / 1.50/1.50/1.50 | 3/3 |
| gen/noise/nv12 | 12.7502 | 3589 / 3592 / 2916 | 3684 / 3716 / 3865 | 3622 / 3027 / 3031 | 0.974 / 0.967 / 0.754 | 0.991 / 1.187 / 0.962 | 1.22/1.22/1.22 / 1.22/1.22/1.22 / 1.55/1.55/1.55 | 3/3 |
| gen/photo/i420 | 6.9324 | 2175 / 3551 / 3502 | 2401 / 3562 / 3171 | 1941 / 2737 / 2513 | 0.906 / 0.997 / 1.105 | 1.120 / 1.297 / 1.393 | 1.81/1.81/1.81 / 1.81/1.81/1.81 / 2.48/2.48/2.48 | 3/3 |
| gen/photo/nv12 | 6.9324 | 3310 / 3568 / 3648 | 3134 / 3591 / 3794 | 2364 / 2955 / 3109 | 1.056 / 0.994 / 0.962 | 1.400 / 1.208 / 1.174 | 1.84/1.84/1.84 / 1.84/1.84/1.84 / 2.54/2.54/2.54 | 3/3 |
| gen/ui/i420 | 2.2191 | 6245 / 6164 / 4069 | 6624 / 5589 / 3930 | 6550 / 5253 / 3830 | 0.943 / 1.103 / 1.035 | 0.954 / 1.173 / 1.062 | 0.90/0.90/0.90 / 0.90/0.90/0.90 / 1.11/1.11/1.11 | 3/3 |
| gen/ui/nv12 | 2.2191 | 3470 / 4911 / 5253 | 3966 / 5999 / 5727 | 3628 / 5196 / 5240 | 0.875 / 0.819 / 0.917 | 0.956 / 0.945 / 1.003 | 0.94/0.94/0.94 / 0.94/0.94/0.94 / 1.16/1.16/1.16 | 3/3 |
| real/win_img0/nv12 | 3.8684 | 2594 / 2424 / 2321 | 2670 / 2531 / 2311 | 2196 / 2004 / 2047 | 0.971 / 0.958 / 1.004 | 1.181 / 1.210 / 1.133 | 2.08/2.08/2.08 / 2.08/2.08/2.08 / 2.97/2.97/2.97 | 3/3 |
| real/win_img28/i420 | 5.2580 | 2404 / 1942 / 2011 | 2405 / 2095 / 2208 | 2106 / 1686 / 1862 | 0.999 / 0.927 / 0.911 | 1.142 / 1.152 / 1.080 | 1.89/1.89/1.89 / 1.89/1.89/1.89 / 2.64/2.64/2.64 | 2/3 |
| real/win_img28/nv12 | 5.2580 | 2237 / 1964 / 2252 | 2334 / 2003 / 2306 | 1953 / 1680 / 2002 | 0.959 / 0.980 / 0.977 | 1.145 / 1.169 / 1.125 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.69/2.69/2.69 | 2/3 |

## group weighted MP/s
| group | layout | integrated | opt_avx2 | geometry |
|---|---|---|---|---|
| gen1024 | i420 | 3736.2 / 4074.1 / 3234.8 | 3886.1 / 3885.4 / 2838.8 | 3355.4 / 3350.1 / 2646.1 |
| gen1024 | nv12 | 3603.4 / 3411.1 / 3636.8 | 3663.1 / 3694.4 / 4301.0 | 3182.8 / 3103.9 / 3506.6 |
| real4k | i420 | 2404.1 / 1941.7 / 2010.7 | 2405.4 / 2095.5 / 2208.0 | 2105.6 / 1686.0 / 1862.4 |
| real4k | nv12 | 2402.6 / 2170.0 / 2285.9 | 2490.9 / 2236.4 / 2308.5 | 2067.7 / 1827.7 / 2024.7 |

### 5.2c 空闲偶数复测（loadavg 起止 0.82–1.08；`gen/` + `real/` 11 个偶数场景，25×3，CPU1）

在上述复测之后，机器进入空闲窗口（`ps` 仅 systemd 等约 0% CPU 进程），用同一现有二进制再次重跑（结果 `results/quiet_idle_round{1,2,3}.json`/`.log`，汇总 `results/quiet_idle/`：`TABLES.md`、`summary.json`、`bench_rows.csv`、`paired_rows.csv`、`paired_summary.csv`、`group_summary.csv`）。三轮起止 loadavg：R1 0.82→0.92、R2 0.92→1.08、R3 1.08→1.08（`/proc/loadavg` 1 分钟值；5 分钟值 1.26–1.30 为前一段负载的衰减，15 分钟值 2.51–2.53 为更早 compile/bench 的余量）。

## rounds
- R1: loadavg 0.82 1.26 2.53 1/736 43650 -> 0.92 1.28 2.53 3/735 43678, cpu=1, samples=25
- R2: loadavg 0.92 1.28 2.53 1/735 43682 -> 1.08 1.30 2.52 2/735 43706, cpu=1, samples=25
- R3: loadavg 1.08 1.30 2.52 1/735 43710 -> 1.08 1.29 2.51 3/736 43744, cpu=1, samples=25

## per-scenario (MP/s per round | paired speed ratio integrated/base per round | instr/B)
| id | bpp | integrated MP/s | opt_avx2 MP/s | geometry MP/s | vs opt_avx2 | vs geometry | instr int/opt/geo | >=2G |
|---|---:|---|---|---|---|---|---|---:|
| gen/gradient/i420 | 2.9619 | 4196 / 4817 / 3393 | 3807 / 4169 / 3391 | 3339 / 3622 / 2625 | 1.102 / 1.155 / 1.001 | 1.257 / 1.330 / 1.293 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.77/2.77/2.77 | 3/3 |
| gen/gradient/nv12 | 2.9619 | 3293 / 4098 / 2639 | 3696 / 4814 / 2943 | 3134 / 3738 / 2077 | 0.891 / 0.851 / 0.897 | 1.051 / 1.096 / 1.271 | 1.97/1.97/1.97 / 1.97/1.97/1.97 / 2.81/2.81/2.81 | 3/3 |
| gen/noise/i420 | 12.7502 | 2891 / 4553 / 3069 | 2759 / 4082 / 2707 | 2949 / 4120 / 2571 | 1.048 / 1.116 / 1.133 | 0.980 / 1.105 / 1.194 | 1.18/1.18/1.18 / 1.18/1.18/1.18 / 1.50/1.50/1.50 | 3/3 |
| gen/noise/nv12 | 12.7502 | 3279 / 4551 / 3004 | 3349 / 5093 / 3079 | 2723 / 4518 / 2906 | 0.979 / 0.894 / 0.976 | 1.204 / 1.007 / 1.034 | 1.22/1.22/1.22 / 1.22/1.22/1.22 / 1.55/1.55/1.55 | 3/3 |
| gen/photo/i420 | 6.9324 | 3266 / 3570 / 2862 | 3509 / 3856 / 3103 | 2778 / 3058 / 2227 | 0.931 / 0.926 / 0.922 | 1.176 / 1.168 / 1.285 | 1.81/1.81/1.81 / 1.81/1.81/1.81 / 2.48/2.48/2.48 | 3/3 |
| gen/photo/nv12 | 6.9324 | 3012 / 3525 / 2765 | 2921 / 3776 / 2823 | 2207 / 3148 / 2229 | 1.031 / 0.933 / 0.979 | 1.365 / 1.120 / 1.241 | 1.84/1.84/1.84 / 1.84/1.84/1.84 / 2.54/2.54/2.54 | 3/3 |
| gen/ui/i420 | 2.2191 | 4893 / 6194 / 3921 | 5530 / 6687 / 3884 | 5212 / 6157 / 3920 | 0.885 / 0.926 / 1.010 | 0.939 / 1.006 / 1.000 | 0.90/0.90/0.90 / 0.90/0.90/0.90 / 1.11/1.11/1.11 | 3/3 |
| gen/ui/nv12 | 2.2191 | 4278 / 6238 / 4825 | 4646 / 6862 / 4605 | 4857 / 5696 / 5017 | 0.921 / 0.909 / 1.048 | 0.881 / 1.095 / 0.962 | 0.94/0.94/0.94 / 0.94/0.94/0.94 / 1.16/1.16/1.16 | 3/3 |
| real/win_img0/nv12 | 3.8684 | 2341 / 2492 / 2388 | 2459 / 2630 / 2372 | 2090 / 2166 / 2006 | 0.952 / 0.947 / 1.007 | 1.120 / 1.151 / 1.190 | 2.08/2.08/2.08 / 2.08/2.08/2.08 / 2.97/2.97/2.97 | 3/3 |
| real/win_img28/i420 | 5.2580 | 1995 / 2337 / 2090 | 2153 / 2322 / 2174 | 1724 / 2049 / 1881 | 0.926 / 1.006 / 0.961 | 1.157 / 1.140 / 1.111 | 1.89/1.89/1.89 / 1.89/1.89/1.89 / 2.64/2.64/2.64 | 2/3 |
| real/win_img28/nv12 | 5.2580 | 2281 / 2196 / 2175 | 2384 / 2317 / 2127 | 2080 / 1869 / 1797 | 0.957 / 0.948 / 1.023 | 1.097 / 1.175 / 1.211 | 1.93/1.93/1.93 / 1.93/1.93/1.93 / 2.69/2.69/2.69 | 3/3 |

## group weighted MP/s
| group | layout | integrated | opt_avx2 | geometry |
|---|---|---|---|---|
| gen1024 | i420 | 3653.6 / 4604.1 / 3265.3 | 3666.7 / 4475.8 / 3215.5 | 3360.0 / 3967.4 / 2713.5 |
| gen1024 | nv12 | 3406.1 / 4406.2 / 3123.3 | 3550.0 / 4910.2 / 3236.3 | 2973.0 / 4072.9 / 2714.6 |
| real4k | i420 | 1994.7 / 2337.0 / 2089.6 | 2153.3 / 2322.3 / 2173.9 | 1724.4 / 2049.2 / 1880.6 |
| real4k | nv12 | 2310.7 / 2334.8 / 2276.9 | 2421.2 / 2463.6 / 2242.6 | 2084.9 / 2006.5 / 1895.6 |

### 5.3 配对差异小结

- **奇数尺寸 + syn_chart**：integrated/opt_avx2 = 3.294–7.018×（场景中位比的中位 5.492×）；integrated/geometry = 1.086–1.317×（中位 1.249×）；instr/B integrated 为 opt_avx2 的 0.111–0.220×、geometry 的 0.676–0.736×。odd 12 条流 integrated 三轮 20/36 次 ≥2G（MP/s 全轮范围 1561–3020），syn_chart 6/6 ≥2G（2732–4272 MP/s）。geometry 的旧 645,627 覆盖与 6 奇尺寸收益在统一实现中保留。
- **偶数几何（前有原快路径）**：integrated/opt_avx2 instr/B 比 0.999–1.001（逐项指令完全一致）。三轮 paired 速度比（场景中位）：正式高负载 gen1024 0.961、real4k 0.945；中载专项 gen1024 0.938、real4k 1.017；低负载（loadavg 1.95–2.04）gen1024 0.995、real4k 0.972；**空闲（loadavg 0.82–1.08）gen1024 0.951（0.891–1.115）、real4k 0.957（0.952–0.961）**。空闲复测确认回退仍在：`gen/gradient/nv12` 0.891×、`gen/photo/i420` 0.926×、`gen/ui/nv12` 0.921×、`gen/ui/i420` 0.926×、`real/win_img0/nv12` 0.952×、`real/win_img28/nv12` 0.957× / `i420` 0.961×、`gen/noise/nv12` 0.976×、`gen/photo/nv12` 0.979×；`gen/gradient/i420` 1.102×、`gen/noise/i420` 1.116× 反而更快。cycles/B 中位：偏慢场景高 1.03–1.15×（gradient/nv12 1.149、noise/nv12 1.097、ui/i420 1.073、ui/nv12 1.064、win_img0 1.062、photo/i420 1.049），偏快场景 0.88–0.925×；branch/B、branch-miss/B 与指令数逐项相同。判断是合并后同一 `decode_420_impl` 增大导致偶数路径代码布局/取指（DSB/ICache）微架构变差；`-falign-loops=32 -falign-functions=64` 对照复测未消除，属**未解决的回退**，建议后续把偶数快路径保留为独立 noinline 函数/独立 TU（或按原 isa-opt 实现直接分派）再测。
- **相对 geometry（SSE2，无 AVX2）**：按场景三轮中位比，正式轮 gen1024 0.983–1.260×（中位 1.147×；ui/i420 0.972–1.131 与 ui/nv12 0.996–1.206，个别轮次略低于 1）、real4k 1.154–1.210×（中位 1.184×）、奇数 1.086–1.317×（中位 1.249×）、syn_chart 1.205–1.315×（中位 1.26×）；低负载偶数复测 gen1024 0.956–1.297×（中位 1.058×）、real4k 1.142–1.181×（中位 1.145×）；空闲复测 gen1024 0.962–1.293×（中位 1.101×）、real4k 1.141–1.175×（中位 1.151×）。instr/B 0.698–0.816×（偶数）与 0.676–0.755×（奇数含 syn_chart）。
- **≥2G 计数（正式轮，三轮全轮）**：gen1024 8/8 场景 24/24；syn_chart 2/2 场景 6/6；odd 中 paper_grey_oddw/nv12、ribbon_oddh i420/nv12、shot_game_character i420/nv12 各 3/3，其余未全轮 ≥2G；real4k 仅 win_img0/nv12 1/3，win_img28 nv12/i420 0/3。这是高负载（loadavg 5.1–6.3）与桌面共享环境的绝对值，不可与第五轮 quiet（loadavg 1.4–2.2）的 2G 结论直接比较。
- 编码器：本报告未把编码吞吐列为验收项（任务指定留给 encoder-bench）；编码正确性/码率由 1590+7040 条流的双向还原与 enqueue/scan 验证，码率 bpp 见 5.1 表列（`{2,4,5}`，含 32 B canonical 头；与 lean-hot 相同 payload 故 bpp 同值）。

## 6. 局限与未解决项

1. **偶数快路径微架构回退**（见 5.3）：空闲复测（loadavg 0.82–1.08）确认回退仍在：整体 gen1024 中位 0.951×、real4k 0.957×；`gen/gradient/nv12` 0.891×、`gen/photo/i420` 0.926×、`gen/ui/nv12` 0.921×、`gen/ui/i420` 0.926×、`real/win_img0/nv12` 0.952× 等；指令/分支/branch-miss 相同，cycles/B 高 1.03–1.15×（个别 i420 场景 cycles 反而低 0.88–0.925×）。未定位到可复现的源码层修复，属遗留。奇数/通用路径无此问题（相对 geometry 明显更快）。
2. **负载条件**：正式轮 loadavg 5.15–6.26；中载专项 4.42–4.74；低负载复测起步止 1.95–2.04；空闲复测起步止 0.82–1.08（无其它吃 CPU 进程；5/15 分钟均值仍受此前负载衰减影响）。空闲复测中 gen1024 integrated 24/24 ≥2G，real4k 8/9（win_img28 nv12 3/3、i420 2/3、win_img0/nv12 3/3）。绝对 MP/s 仍只作同轮 paired 参考。
3. **alpha=1 未在 core 实现**：仅 canonical 头/公式/接口，解码返回 UNSUPPORTED；RGBA32/YUVA420P/NV12A 的实际 alpha 性能/正确性由 integrate-alpha（task-28）补。
4. **保留位功能未实现**：字典、共享组标签、多 Slice、行 padding（非紧排）均只保留位并在 v1 拒绝/不支持；解码 API 假设紧排行缓冲；未做跨布局（如 I420↔NV12）转换往返（只在同一布局内）。
5. **仅 x86-64 GCC 16.2.1 / AVX2**；AArch64 标量正确性未在本轮重测（沿用 isa-opt 第三轮 QEMU 33,245/0 结论，不含本次 canonical/几何合并）；未测 Clang/其它 CPU。NT 变体只做正确性（1,254,636/0），未做性能。
6. 编码器仍为 lean-hot 编码；`dict-tiers none` 更快的编码器留给 encoder-bench；本轮未生成带字典/共享标签的 canonical 流。

## 7. 复跑

```bash
# WSL，工作目录 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
bash research/qoi-next/integrate-core/build.sh all
# 正确性（CPU1 或按脚本；四个变体各 1,254,636 checks / 0）
QN_CORE_SKIP_BUILD=1 QN_CORE_SKIP_TESTS=0 bash research/qoi-next/integrate-core/run_tests.sh   # 默认变体
QN_CORE_VARIANT=sc  ... run_tests.sh ; QN_CORE_VARIANT=gen ... ; QN_CORE_VARIANT=nt ...
# 或一次跑完 build+四变体+bench
bash research/qoi-next/integrate-core/run_all.sh
# 配对基准（smoke 3×1，随后 25×3）
bash research/qoi-next/integrate-core/run_bench.sh
# 专项偶数复测
taskset -c 1 bin/qoi-next-research/build-integrate-core/core_bench --cpu 1 --round R --samples 25 --warmup 3 --items 'gen/,real/' --out research/qoi-next/integrate-core/results/quiet_even_roundR.json
python3 research/qoi-next/integrate-core/summarize.py --out-dir research/qoi-next/integrate-core/results/quiet_even --prefix quiet_even research/qoi-next/integrate-core/results/quiet_even_round{1,2,3}.json
# 低负载偶数复测（现有二进制；每轮起止 loadavg 记录在 JSON loadavg_at_start/end 与 log）
for r in 1 2 3; do taskset -c 1 bin/qoi-next-research/build-integrate-core/core_bench --cpu 1 --round $r --samples 25 --warmup 3 --items 'gen/,real/' --out research/qoi-next/integrate-core/results/quiet_lowload_round$r.json > research/qoi-next/integrate-core/results/quiet_lowload_round$r.log 2>&1; done
python3 research/qoi-next/integrate-core/summarize.py --out-dir research/qoi-next/integrate-core/results/quiet_lowload --prefix quiet_lowload research/qoi-next/integrate-core/results/quiet_lowload_round{1,2,3}.json > research/qoi-next/integrate-core/results/quiet_lowload/TABLES.md
# 空闲偶数复测（相同命令，输出 quiet_idle_roundR.json；空闲窗口由 /proc/loadavg 与 ps 确认）
for r in 1 2 3; do taskset -c 1 bin/qoi-next-research/build-integrate-core/core_bench --cpu 1 --round $r --samples 25 --warmup 3 --items 'gen/,real/' --out research/qoi-next/integrate-core/results/quiet_idle_round$r.json > research/qoi-next/integrate-core/results/quiet_idle_round$r.log 2>&1; done
python3 research/qoi-next/integrate-core/summarize.py --out-dir research/qoi-next/integrate-core/results/quiet_idle --prefix quiet_idle research/qoi-next/integrate-core/results/quiet_idle_round{1,2,3}.json > research/qoi-next/integrate-core/results/quiet_idle/TABLES.md
```

构建产物只在 ignored `bin/qoi-next-research/build-integrate-core/`；结果与报告在 `research/qoi-next/integrate-core/`。
