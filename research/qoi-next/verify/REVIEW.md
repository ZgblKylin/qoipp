# QOI Next 评估交付独立复核

## 复核对象与结论

复核对象为 [docs/qoi-next-evaluation.md](../../../docs/qoi-next-evaluation.md)（255 行，复核快照 SHA-256 `a45cf5993f863be92b543765ea9540c9641940e3a0a97a28e68466b8a0f65bd0`），以及 [research/qoi-next/README.md](../README.md) 指向的 analysis、bench、fastpath、arm64、prototype 各报告与关键原始 JSON/CSV。工作目录为 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`，构建与测试在 WSL2 x86-64 中执行，复核日期为 2026-12-25。

**结论：通过。** 综合报告的关键数字与源报告、原始 JSON/CSV 及日志一致；要求的快速测试全部复跑通过；相对链接有效，交付文档未发现乱码或占位符；工作树无意外修改，证据链完整。发现若干次要的文字、口径限定与数值边界问题，列于第二节；未发现影响主要结论的硬错误，建议 lead 在定稿前修正这些表述。

本次复核只写入本文件，未修改 `docs/` 或 `research/qoi-next/` 的其他子目录，未执行 `git add`、`git commit` 或暂存操作。所有构建与测试输出位于 `/tmp/qoi-next-verify-*`；arm64 复跑在 `/tmp` 的复制树中进行，没有覆盖仓库 `arm64/logs/` 的原始证据。

## 一、核对通过项

### 1.1 统计数字（analysis）

从 `analysis/results/e2_residuals_and_blocks.json` 的 `totals.bpp`、`totals.modes` 复算，并与报告逐图核对，19 张图的基线 bpp 与模式占比全部一致。摘要如下：

| 类别 | 综合报告值（源报告同值） | 复核来源 |
|---|---|---|
| 生成 RGB24 | photo_3ch 15.157、ui_3ch 3.532、gradient_3ch 5.710、noise_3ch 25.500、alpha_4ch 12.682 bpp；QOI 分别 18.010、0.195、5.022、31.984、22.303 | `e2` 的 `totals.bpp`；`e1` 的 `qoi.total_bpp` |
| 生成 4:2:0 | photo 7.128、ui 2.313、gradient 2.965、noise 12.750、alpha 10.361 bpp；QOY 分别 5.900、0.235、2.349、13.938、8.817 | `e2` 的 `totals.bpp`；`e1` 的 `qoy.total_bpp` |
| 真实 RGB24 | 9.592 / 14.025 / 19.138 bpp；QOI 5.795 / 8.295 / 13.929 | `e2`、`e1`（win_img0/28/50） |
| 真实 I420 | 3.986 / 5.458 / 9.011 bpp；QOY 3.321 / 4.468 / 6.620 | `e2`、`e1`（win_img0/28/50） |
| 生成 photo 4:2:0 模式占比 | DIFF2 0.27%、DIFF4 93.30%、RAW 6.43% | `e2` 的 `totals.modes`（264 / 91715 / 6325，共 98304 块） |
| photo_3ch 模式占比 | DIFF4 86.19%、RAW 13.81% | `e2` 对应记录 |
| 真实图 RAW 区间 | RGB 7.38%–53.10%，I420 7.67%–47.14% | `e2` 六张真实图 |

E2b 与 E3–E8 的抽查结果：

- E2b：`e2b_tier_width.json` 的 `totals.variants` 与综合报告 §2.2 的表逐项一致。生成 photo 4:2:0 的 (a)/(b)/(c)/(d) 为 7.136/7.128/6.508/6.508；真实 I420 的 (b)→(c) 为 3.986→3.710、5.458→4.704、9.011→8.058；alpha_4ch 的 (c)→(d) 为 12.426→12.097。photo 的 3 bit、5 bit 档贡献复算为 0.425 bpp、0.196 bpp，6 bit 为 0 块，与报告一致。
- E3/E3b：`e3_dictionary.json` 中 ui_3ch 的 none / direct_sum / direct_fnv1a / direct_fmix / fifo 为 3.532 / 3.319 / 3.399 / 1.515 / 1.504 bpp；ui_4ch 为 4.064 / 3.826 / 3.906 / 2.159 / 2.004；YUV ui 为 2.313 / 1.317 / 1.549 / 0.792 / 0.754。真实图最优字典相对无字典的 bpp 改善最大为 win_img0 I420 的 0.083（3.986→3.903），命中率最大 3.24%，符合“≤3.2%、≤0.09”的表述（报告取一位/两位小数）。`e3b_write_policy.json` 中 FIFO 的 ui_4ch 2.004→2.383、ui_3ch 1.504→1.877、YUV ui 0.754→1.200，命中率 99.82%→82.29%、99.82%→81.50%、99.74%→71.89%，与报告一致。
- E4：`e4_rgb_transform.json` 的真实 RGB 无字典 bpp 9.592→8.086、14.025→9.657、19.138→16.718；叠加 FIFO 后 7.988 / 8.943 / 16.205；生成 photo_3ch 15.157→20.151、alpha_4ch +0.930、gradient +0.089、UI −0.955；全部与报告一致。
- E5：`e5_block_size.json` 的族均值与报告 §2.5 一致（真实 RGB 14.308/14.252/15.100、真实 I420 6.060/6.152/6.726、生成 RGB24 13.494/12.475/12.600、生成 I420 6.754/6.289/6.371）。
- E6：`e6_predict_y.json` 的 `predictors.*.estimated_bpp` 与报告 §2.6 表一致。例如生成 photo 的 LEFT/UP/Average/Gradient 为 7.128/7.044/7.024/8.405；真实三张 I420 的 Paeth 为 3.907/5.353/8.866（相对 LEFT 的 −0.079/−0.106/−0.144）。
- E8：`e8_group_match.json` 的生成 UI 重复占比 91.39%（RGB）/67.60%（4:2:0），真实图最高 0.83%（win_img0 RGB，最大连续 11 组），理想下界 bpp 2.693/2.619/1.891 与报告一致。

### 1.2 bench 原始 JSON 复算（E2、E7–E11、MT、真实 4K）

直接对 `bench/results/core_gen.json`、`core_real_small.json`、`core_real_big.json`、`mt_all.json` 重算后，与报告 §4 一致：

| 项目 | 复算值 | 报告值 |
|---|---|---|
| DIFF2 去掉（`proto-diff4`） | 16 场景 bps 中位 +0.11%，最大 +68.00%；编码/解码中位 0.996×/1.012× | 一致 |
| 字典 none | 编码/解码中位 1.133×/1.069×；bps 最大 +140.09% | 一致 |
| 字典 FIFO | 编码/解码中位 0.807×/1.080×；bps 最小 −38.37%；16/16 场景解码更快 | 一致 |
| RGB 变换 | 生成 5 个 RGB 场景 bps 中位 +2.83%，范围 −38.12%–+32.95%；编码/解码中位 0.768×/1.064× | 一致 |
| RAW 跳步 r=4 | bps 最大 +0.51%；noise 编码 1.17–1.21×；photo RGB bps +0.26% | 一致 |
| RAW 跳步 r=8 | 16 场景 bps 全不变；noise 编码 1.09–1.17× | 一致 |
| 长匹配 | UI bps −51.85%/−49.55%；UI 解码 0.69–0.77×；其余 13 场景 bps 不变 | 一致 |
| Tag16 / Tag32 | bps 中位 +0.71%/+0.36%；解码中位 1.004×/1.003× | 一致 |
| SWAR | 解码中位 1.026×，12/16 更快，范围 0.94–1.14× | 一致 |
| Slice 单线程 | 8/16/32 行 bps 中位 +0.11%/+0.06%/+0.03%，最大 +8.68% | 一致 |

25 场景 × 3 种切片行数 × 4 种线程数共 300 行 MT 记录；以同场景同切片行数的 1 线程为基准复算，2 线程中位 1.81–1.84×、4 线程 2.74–3.00×、8 线程 4.50–4.74×，8 线程最高 5.42–5.50×，与报告一致。

真实 4K 的 6 个场景各含 13 个代表 op，共 78 行；win_img0/win_img28 的 RGB 变换 9.578→8.003、13.988→9.008，默认解码 41.5/42.4 MP/s，变换后 50.1/50.7 MP/s；QOI/QOY、LZ4 与原型默认值均与报告 §4.1、§4.3 一致。`core.csv`（586 行数据）与 `mt.csv`（300 行数据）抽查与 JSON 一致。

样本级校验计数复算：`core_gen` 428 个 op、`core_real_small` 80 个、`core_real_big` 78 个，共 586 个 op × 50 次 = 29,300；MT 300 行 × 25 = 7,500；合计 36,800，与报告一致。

### 1.3 fastpath 与测试计数、行数

- `fastpath/results/bench_o2_sse2.json` 的 photo/nv12 主表逐项与报告 §5.1 一致：memcpy 21,055.7、LZ4 6,822.2、qoypp 599.7、proto-default 106.5、fast-scalar-direct 426.5、fast-swar-direct 605.3、fast-simd-direct 1,035.1、fast-simd-fifo 2,851.7、fast-simd-none 3,547.3 MP/s；对应 TSC cyc/B、HW cyc/B、instr/B 与 bpp 7.128 均一致。三种字典模式在生成 photo 上的 INDEX 均为 0、码流 bpp 同为 7.128。
- I420：fast-simd-none/fifo/direct 3,660.0/2,978.1/1,035.7 MP/s；RGB24：642.6/600.5/312.4 MP/s，bpp 15.157；ISA 敏感性 JSON 中 `-mssse3`/`-mavx2` 的 NV12 none 3,977.9/3,919.9、FIFO 2,933.9/3,204.7、direct 1,056.9/1,007.8 MP/s，与报告一致。
- 专用编码器：photo/nv12 fast-enc-direct 943.7 MP/s、7.46 instr/B、7.128 bpp；fast-enc-none 3,022.7 MP/s、2.65 instr/B；i420 none 3,423.4；rgb24 direct/none 316.5/580.6，均与报告一致。LZ4 1,051.0 MP/s、7.55 instr/B、11.959 bpp 亦一致。
- 辅助场景：win_img28/nv12 fast-simd direct/FIFO/none 651.2/995.7/1,059.5 MP/s，标签分布 RUN 16.33%、INDEX 1.71%、DIFF2 28.70%、DIFF4 43.35%、RAW 9.91%；UI/nv12 fast-simd 2.37–2.55 G，标量/SWAR direct 约 2.62–2.73 G；noise/nv12 fast-simd none/FIFO 2,106.0/2,279.0、LZ4 9,472.2、qoypp 665.4 MP/s；均与报告一致。
- 行数：`build.sh count` 输出 `qoi_next_proto.c` 1507 行、`qoi_next_proto.h` 118 行（非空非注释），合计 1625 行，仅大括号 253 行；与报告 §3.3 及 `prototype/README.md` 一致。`qoi-next-plan.md` 的预算为 RGB/RGBA ≤600 行、含 YUV ≤800 行，报告引用无误。
- 测试计数：原型自测 37,911 checks/0 failures；fastpath 4,887 checks/0 failures；arm64 功能 `pass=73081 fail=0 skip=0`、错误 `pass=1085 fail=0`、C++ `pass=16 fail=0`、原型自测 37,911 checks/0 failures；均与报告一致。`logs/functional.log`、`errors.log`、`cxx.log`、`proto-selftest.log` 与 `exit-codes.txt` 中均有对应原文。

### 1.4 复跑命令与结果

在 WSL 的工作树根目录执行（构建均指向 `/tmp`，或指向 `/tmp` 的复制树）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
QN_BUILD_DIR=/tmp/qoi-next-verify-proto ./research/qoi-next/prototype/build.sh test
QN_BUILD_DIR=/tmp/qoi-next-verify-proto ./research/qoi-next/prototype/build.sh san
QN_BUILD_DIR=/tmp/qoi-next-verify-proto ./research/qoi-next/prototype/build.sh count
QNF_BUILD_DIR=/tmp/qoi-next-verify-fastpath ./research/qoi-next/fastpath/build.sh
/tmp/qoi-next-verify-fastpath/fastpath_test
```

结果：原型 test 与 san 均为 `37911 checks, 0 failures`；行数输出为 1507/118 行；fastpath 构建成功，`fastpath_test: 4887 checks, 0 failures`。

arm64 复跑在 `/tmp/qoi-next-verify-arm64` 中复制 `arm64` 目录，并以符号链接提供只读的 `prototype` 与 `bin/qoi-next-research/data`，设置 `ARM64_BUILD_DIR=/tmp/qoi-next-verify-arm64-build` 后运行 `research/qoi-next/arm64/build_and_test.sh`。结果 `RESULT: PASS`：`SUMMARY pass=73081 fail=0 skip=0`、`ERROR-SUMMARY pass=1085 fail=0`、`CXX-SUMMARY pass=16 fail=0`、原型自测 `37911 checks, 0 failures`，四个程序 exit 0。仓库内 `arm64/logs/` 的时间戳保持复核前的 2026-12-24 23:42:40（本地时间），没有被此次复跑覆盖。

### 1.5 链接、字符与工作树

- 对 `docs/` 与 `research/` 下全部 41 个 Markdown 文件解析相对链接，目标文件均存在，未发现断链。综合报告引用的 `../qoi-next-plan.md`、`../research/qoi-next/...`、`../research/qoi-next/analysis/REPORT.md` 等均可解析。
- 本次交付相关的 13 份报告/README 中未发现 U+FFFD 替换字符、TODO、TBD、FIXME、PLACEHOLDER、待补、占位等占位内容；中文正文连贯，未见乱码。
- `git status --short` 只显示 `?? docs/qoi-next-evaluation.md` 与 `?? research/`；`git diff --stat` 为空，无已跟踪文件修改、无暂存内容。`research/` 下未发现 `.o`、`.exe`、`.out`、`.a`、`.so`、`.pyc` 等构建残留，也没有 `build/` 或 `__pycache__/` 目录。
- `bin/qoi-next-research/` 位于被 `.gitignore` 的 `/bin/` 下；`data/real/manifest.json` 与 9 个 raw 文件的 SHA-256 一一匹配。`analysis/results/verification.json` 的 14 项检查全部为 `true`；其 `result_sha256` 的 23 个结果文件与 `source_sha256` 的 2 个脚本哈希均与当前文件一致；`bench/results/proto_and_binary.sha256` 与当前 `qoi_next_proto.c/.h` 及 `build/bench-b/` 的基准二进制一致。
- arm64 `logs/` 的 `build.log`、`binaries.txt`、`exit-codes.txt` 与报告描述一致：4 个最终二进制为 AArch64、静态链接、无 PT_INTERP；环境探针记录 QEMU 10.2.3 与 `QEMU_CPU=no-such-cpu` 被拒绝的证据。

## 二、发现的问题与建议修正

以下问题均属于文字或口径限定，不改变主要结论；按影响程度排序。

1. **第 153 行“低于”方向写反。** 原文称 bench 默认 direct 的 UI 码率（`ui/rgb24` 2.440、`ui/i420` 0.964）低于统计中直接 fmix（1.515/0.792）与 FIFO（1.504/0.754）。但 2.440 高于 1.515，0.964 高于 0.754/0.792；该句数值与比较词矛盾。建议改为“高于统计中直接 fmix 与 FIFO 的码率”或“不如直接 fmix 与 FIFO”。
2. **第 150 行与第 213 行把 E6 的最终收益写成“最多 −1.5% / ≤1.5% bpp”，缺少“bench 默认字典下”的限定。** `bench` 的 −1.18%/−1.45% 是在默认 direct 字典基线下的结果；统计 E6 的无字典模型显示，生成 UI 与 gradient 的 UP 为 2.313→1.843（−0.470 bpp，−20.3%）与 2.965→2.252（−0.713 bpp，−24.0%），第 94 行也明确写了这是“整个数据集中最大的收益”。建议把第 150 行改为“bench 默认字典下 UP/Average 最多约 −1.5% bpp”，并把第 213 行的“只有 ≤1.5% bpp”改为“除 UI/渐变的无字典收益外，其余收益有限”，否则与 E6 数据和第 94 行自相矛盾。
3. **第 243 行“未测……NEON/x86 intrinsics”与第 5 节矛盾。** fastpath 明确实现并测量了 SSE2、SSSE3、AVX2 intrinsics；第 22 行也把“x86 内联优化”列为范围外。建议改为“未做 NEON/ARM 路径的性能验证；x86 仅实现 fastpath 的 SSE2/SSSE3/AVX2 微基准，未覆盖更大范围的 intrinsics 优化”。
4. **第 221 行“编码器查找成本尚未测量”易被读成与已测结果矛盾。** 原型 FIFO 编码已测得相对默认 0.807×（慢 19.3%），报告第 211 行也引用了该数；未实现的是 fastpath 的优化 FIFO 编码器。建议改为“fastpath 的优化 FIFO 编码器尚未实现，优化实现中的查找成本未测”。
5. **第 76 行 7 bit 档的收益范围偏窄。** 按 `e2b_tier_width.json` 复算 (c)→(d)：alpha_4ch 为 0.328 bpp、win_img50 RGB 为 0.393 bpp、win_img50 I420 为 0.141 bpp，范围约 0.14–0.39 bpp，而不是“0.1–0.3 bpp”。同句“win_img28 I420 的收益来自 3/4/5/6 多档共同”中，4 bit 已是 (b) 基线已有档位，从 (b) 到 (c) 的增量来自 3/5/6 bit。建议修正数值范围并区分基线档位与新增档位。
6. **第 94 行与第 150 行“Gradient 在 photo/alpha 恶化 18%”覆盖不全。** 实测 photo、alpha/i420、alpha/nv12 为 +17.9%，alpha/yuva420p 为 10.209→11.486（+12.5%）。建议改为“photo 及 alpha 的 4:2:0 为约 +18%，alpha/yuva420p 为 +12.5%”或“最高约 18%”。
7. **第 22 行“4:4:4/4:2:2 只做正确性与码率模型范围内的验证”不准确。** `analysis/REPORT.md` 的局限明确说明统计只覆盖 RGB/RGBA 与 4:2:0/YUVA420P，生成集没有 4:4:4/4:2:2 专用生成器；4:4:4/4:2:2 只有原型与 arm64 的正确性覆盖。建议改为“4:4:4/4:2:2 只做正确性验证，不参与本轮 bpp 统计模型”。
8. **第 179 行 ISA 数值未标明为 NV12。** 该组数字与 `fastpath/results/bench_o2_ssse3_photo.json`、`bench_o2_avx2_photo.json` 的 photo/nv12 相符；I420 的值不同（none 3,856.5/3,899.5、FIFO 2,998.5/3,145.1、direct 998.9/956.3 MP/s）。建议在“4:2:0”后注明“NV12”。
9. **第 157 行“Tag16 对真实图 bps 基本不变”略弱化了代价。** 4K 代表场景中 `proto-tag16` 相对默认的 bps 实际增加 0.67%–1.20%，`bench/REPORT.md` 也称“+1.2% 是可见代价”。建议注明“Tag16 在 4K 上约 +0.7%–1.2% bps”。
10. **第 80 行可补充两种 FNV 实现不同。** 统计中的 `fnv1a` 为 32 位 FNV-1a 后取低 6 位（ui_3ch 3.399 bpp），原型默认 direct 为 64 位 FNV-1a 后折叠 `h ^= h >> 32` 再取低 6 位（bench ui/rgb24 2.440 bpp）；报告只说“自身 FNV 折叠实现”，未点明两者不可直接等同。建议补充一句话，避免读者把 2.440 与 3.399 当作同一哈希。
11. **第 63 行“四方括号”为笔误。** 建议改为“四个变体”或“四组括号”。

## 三、复核边界

- 未重新运行 `bench/scripts/run_bench_all.sh` 的完整计时套件；吞吐、周期与 instr/B 仅对现有原始 JSON 做复算并抽查 CSV，与报告一致，但没有在本轮重新测时。`analysis/run_stats.sh` 也未从零重跑；已核对 `verification.json` 的 14 项检查、结果文件与源码哈希、关键 JSON/CSV 数值。
- 未逐条核验 `notes/literature.md` 的外部资料内容与外部 URL 可达性；只检查了交付文档的本地相对链接与文本完整性。
- AArch64 只在 QEMU user-mode 下复跑了功能测试；未在 Cortex-A78AE 或 Cortex-A76 实机运行，也未据此作任何性能、周期或指令数结论。
- 复核快照如上；若 lead 在本复核后修改综合报告，应重新对照本文件第二节的逐项建议与更新后的行号。
