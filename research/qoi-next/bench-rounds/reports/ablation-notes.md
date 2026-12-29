# qoi-next 第 9–14 轮不必要性能回退消融实测备注

## 1. 范围与插件配置

正式结果目录 `research/qoi-next/bench-rounds/results/ablation/` 为一次同 run 实测：9 个 label 在同一 driver 进程内随机交错，按 round 配对。新增 3 个消融插件（只改 ignored 构建目录中的头文件副本），其余 6 个复用已有插件。

| label | 角色 | 实现源（头文件） | 适配器 | 配置 |
|---|---|---|---|---|
| r09_c99ref | R9 原版（复用） | `research/qoi-next/c99ref/qoi_next.h` | `adapters/round09/r09_c99ref.c` | RGB/RGBA/YUVA420P flags=0；I420 flags=QOI_NEXT_YUV9_DEFAULT(7)；decode KEEP；legacy QNRG/QNA9/QNY9 容器 |
| r10_c99ref10 | R10 原版（复用） | `research/qoi-next/c99ref10/qoi_next.h` | `adapters/round10/r10_c99ref10.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=QOI_NEXT_ROW_RUN(1)；decode KEEP；QNC2 |
| r10_crc_table | 消融：R10 + 查表 CRC | ignored `groups/ablation/include/r10_crc_table/qoi_next.h`（c99ref10 副本） | `adapters/ablation/r10_crc_table.c` | 与 r10_c99ref10 完全相同（flags/colorspace/KEEP） |
| r12_c99ref12 | R12 原版（复用） | `research/qoi-next/c99ref12/qoi_next.h` | `adapters/round12/plugin_c99ref12.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=ROW_RUN(1)（layoutflags 0x15）；decode KEEP |
| r12_nogap | 消融：R12 关闭 gap8 编码 | ignored `groups/ablation/include/r12_nogap/qoi_next.h`（c99ref12 副本） | `adapters/ablation/r12_nogap.c` | 同 r12_c99ref12；仅把 `qn_yuv_put` 中 `qn_row_put(..., rowrun)` 改为传 0（编码器不估长/不发射 gap8；行包络、0x15 flags 与解码端 gap8 解析保留） |
| r14_c99ref14 | R14 原版（复用） | `research/qoi-next/c99ref14/qoi_next.h` | `adapters/round14/r14_c99ref14.c` | RGB/RGBA/I420 flags=0；YUVA420P flags=ROW_RUN(1)；decode KEEP |
| r14_crc_table | 消融：R14 + 查表 CRC | ignored `groups/ablation/include/r14_crc_table/qoi_next.h`（c99ref14 副本） | `adapters/ablation/r14_crc_table.c` | 与 r14_c99ref14 完全相同 |
| upstream_qoi | 固定上游（复用） | `third_party/qoi.h` | 模板插件 | RGB24/RGBA32 |
| upstream_qoy | 固定上游（复用） | `third_party/qoy.h` | 模板插件 | I420/YUVA420P，布局端到端 |

所有 qoi-next 插件均为 public 整图 API：encode/decode 在计时调用内 malloc 输出，调用方 `qnb_free`=free 释放；单线程、C99 标量；decode 均 `QOI_NEXT_KEEP` 并校验流头 w/h/format（r10 还校验 flags）。

## 2. 补丁内容与编译

- **r10_crc_table / r14_crc_table**：复制 c99ref10/c99ref14 的 `qoi_next.h` 到 ignored 目录，仅替换 `qn_crc32` 函数体：bitwise 逐位循环 → c99ref 的 256 项查表实现（首次调用懒初始化表，表生成多项式 0xEDB88320，输入输出取反方式不变）。CRC 调用位置不变：encode 仍在对 `w.p` 写入 4 字节尾前计算 `qn_crc32(w.p, w.n)`，decode 仍在对整条流除尾 4 字节计算并与尾比较。
- **r12_nogap**：复制 c99ref12 的 `qoi_next.h`，仅将 `qn_yuv_put` 内一行 `qn_row_put(w, cur, up, pw, rowrun)` 改为 `qn_row_put(w, cur, up, pw, 0)`。因此 `qn_block` 中 `gap8` 为 0：`qn_gap` 的估长（gl/gu）不执行、tag 15/15 内层候选不发射；但 `rowrun` 仍控制 ROWRUN 行包络与 `ROW_RUN` 入口（编码头仍写 0x15），解码端 `qn_row_get` 仍传 `rowrun`（可解析 gap8，也兼容无 gap8 的合法码流）。
- 被修改的只有 ignored 构建目录下的头文件副本；tracked 的 `research/qoi-next/c99ref*` 未改动。补丁脚本 `bin/qoi-next-research/build-bench-rounds/groups/ablation/scripts/patch_headers.py` 从 tracked 原头重新生成副本与 unified diff（`groups/ablation/diffs/*.diff`）；sha256 记录在 `groups/ablation/sha256.txt`。

补丁要点（完整 diff 见 ignored `groups/ablation/diffs/`）：

```diff
 static uint32_t qn_crc32(const uint8_t *p, size_t n) {
+    static uint32_t tab[256];
+    static int have;
+    if (!have) {
+        for (uint32_t i = 0; i < 256; i++) {
+            uint32_t c = i;
+            for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
+            tab[i] = c;
+        }
+        have = 1;
+    }
     uint32_t c = 0xFFFFFFFFu;
-    while (n--) {
-        c ^= *p++;
-        for (int k = 0; k < 8; k++) c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
-    }
+    while (n--) c = tab[(c ^ *p++) & 255u] ^ (c >> 8);
     return c ^ 0xFFFFFFFFu;
 }
 ```

```diff
-            qn_row_put(w, cur, up, pw, rowrun);
+            qn_row_put(w, cur, up, pw, 0); /* ablation: disable gap8 encoding candidate (row envelope stays on) */
```

编译（GCC 16.2.1；统一 `-O2 -std=c99 -fPIC -shared`，附加 `-Wall -Wextra`；**无 `-march=native`、无任何 ISA/SIMD 开关**）：

```bash
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
G=bin/qoi-next-research/build-bench-rounds/groups/ablation
python3 "$G/scripts/patch_headers.py"
CFLAGS="-O2 -std=c99 -fPIC -shared -Wall -Wextra"
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r10_crc_table" \
  -o "$G/plugins/r10_crc_table.so" research/qoi-next/bench-rounds/adapters/ablation/r10_crc_table.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r14_crc_table" \
  -o "$G/plugins/r14_crc_table.so" research/qoi-next/bench-rounds/adapters/ablation/r14_crc_table.c
gcc $CFLAGS -I research/qoi-next/bench-rounds/template -I "$G/include/r12_nogap" \
  -o "$G/plugins/r12_nogap.so" research/qoi-next/bench-rounds/adapters/ablation/r12_nogap.c
```

（构建脚本：ignored `groups/ablation/build.sh`；插件产物：`groups/ablation/plugins/*.so`）。复用的 r09/r10/r12/r14 插件均为此前同口径 `gcc -O2 -std=c99 -fPIC -shared -Wall -Wextra` 构建产物，未重新编译。

## 3. 验证与输出码流

### 3.1 Smoke

`ROUNDS=1 TARGET_MS=10 WARMUP_MS=10 SEED=20261229` 跑 9 个 label 到 ignored `groups/ablation/smoke/`：
- `verify.csv` 232 行全部 `status=ok` 且 encode_ok=decode_ok=roundtrip_ok=1（7 个四布局插件 × 29 项 + upstream_qoi 14 + upstream_qoy 15）。
- `raw_samples.csv` 64 行（64 job × 1 round），`hw_ok=1` 64/64、`cpu=6`、seed=20261229。

### 3.2 码流等价性/合法性（ctypes 逐项对拍）

脚本 ignored `groups/ablation/scripts/check_ablation_streams.py`（结果 `streams_check.txt` / `streams_check.csv`），对固定 29 项全部 4 布局逐项 encode 并比较：

- 共 174 条插件的编码流（6 个插件 × 29 项）：每条尾部 4 字节 CRC 均等于 `zlib.crc32(stream[:-4])`（little-endian），174/174 通过。
- **r10_crc_table vs r10_c99ref10**：4 布局 29/29 逐字节完全相同（每布局 sha256 相同：rgb24 `b96ea4de…`、rgba32 `711d4c49…`、i420 `53f6fa81…`、yuva420p `c0d9172a…`）；说明查表 CRC 不改码流且 CRC 位置未变。
- **r14_crc_table vs r14_c99ref14**：4 布局 29/29 逐字节完全相同（rgb24 同 r10 `b96ea4de…`、rgba32 `5acc187e…`、i420 `53f6fa81…`、yuva420p `f85f4b43…`）。
- **r12_nogap vs r12_c99ref12**：RGB24/RGBA32/I420 均逐字节完全相同（7/7、7/7、8/8）；仅 YUVA420P 不同（0/7 相同，7/7 项 nogap 更大，无一项更小）。双向交叉解码（r12 解 nogap 流、nogap 解 r12 流）29 项全部回环成功，且各自自有解码回环也全部成功，证明 nogap 码流是合法 0x15 语法。

### 3.3 码流字节/bpp 变化（来自 `stream_sizes.csv`）

| 布局 | r12 字节 | r12 bpp | nogap 字节 | nogap bpp | 字节差 | 差% |
|---|---:|---:|---:|---:|---:|---:|
| RGB24 | 5,636,732 | 5.3733 | 5,636,732 | 5.3733 | 0 | 0.000% |
| RGBA32 | 329,255 | 1.0194 | 329,255 | 1.0194 | 0 | 0.000% |
| I420 | 3,803,167 | 2.6827 | 3,803,167 | 2.6827 | 0 | 0.000% |
| YUVA420P | 367,118 | 0.6129 | 385,226 | 0.6431 | +18,108 | +4.932% |

- 即本消融只影响 YUVA420P 编码码流：关闭 gap8 后码流增加 18,108 B（相对 r12 输出 +4.932%；等价于 gap8 在 nogap 基线上节省 18,108/385,226 = 4.70% 字节），bpp 从 0.6129 增至 0.6431（+0.0302）。
- r10/r14 的查表 CRC 消融码流字节与 bpp 均完全不变（r10：RGB24 5,636,732/5.3733、RGBA32 402,285/1.2456、I420 3,803,167/2.6827、YUVA420P 385,226/0.6431；r14：RGBA32 325,177/1.0068、其余同 r10 的 RGB24/I420，YUVA420P 367,118/0.6129）。
- 说明：I420 的 gap8 路径本来就未启用（I420 的 desc.flags=0 → qn_yuv_put rowrun=0，qn_row_put 已接收 0），故 I420 码流相同；实测中仅 YUVA420P 的码流受此消融影响，RGB24/RGBA32/I420 均作为字节相同的对照。

### 3.4 正式 run

- 结果目录：`research/qoi-next/bench-rounds/results/ablation/`；运行时间 2026-12-29 02:59:04–03:00:41 +08:00（UTC 2026-12-28 18:59:04Z–19:00:41Z），hostname Desktop-ZgblKylin，WSL2 kernel 6.18.58.1-microsoft-standard-WSL2 x86_64，CPU Intel(R) Core(TM) i9-9900K @ 3.60GHz，nproc=16。
- 命令：`ROUNDS=7 TARGET_MS=120 WARMUP_MS=150 SEED=20261229 bash research/qoi-next/bench-rounds/template/run_bench.sh research/qoi-next/bench-rounds/results/ablation <9 个 label=so>`（脚本 ignored `groups/ablation/final_run.sh`）；`flock -x bench.lock` 串行 + `taskset -c 6` / driver `sched_setaffinity` 固定 CPU6。
- 校验：`check_manifest.py` 通过（items=29，raw_bytes=64,503,286，7/7/8/7）；`env.txt`：rounds=7、target_ms=120、warmup_ms=150、seed=20261229、cpu_pinned=6、hw_available=1、plugin_count=9。
- 负载快照：run_before loadavg=0.41 0.23 0.47；run_after=0.89 0.45 0.53（本次 run 耗时约 97 s；计时锁内只有本 run 在 CPU6 计时）。
- `verify.csv` 232 行全部通过（status=ok、encode_ok=decode_ok=roundtrip_ok=1）；`stream_sizes.csv` 232 行；`raw_samples.csv` 448 行 = 64 个 plugin×layout×op job × 7 round，全部 `hw_ok=1`、`cpu=6`、seed=20261229、target_ms=120、round 0..6 完整。
- 覆盖：9 个固定 label（upstream_qoi、upstream_qoy、r09_c99ref、r10_c99ref10、r10_crc_table、r12_c99ref12、r12_nogap、r14_c99ref14、r14_crc_table）；7 个 qoi-next 插件每个 29 项，upstream_qoi 14 项（RGB24 7+RGBA32 7），upstream_qoy 15 项（I420 8+YUVA420P 7）；4 布局 7/7/8/7 共 29 项。

## 4. 同 run 配对结果摘要（实测）

完整逐项倍率、CI、更快轮数与 instr/B/cycles/B 见 `reports/ablation-deltas.md` 与 `results/ablation/pairwise.csv`。以下为本次同 run 实测要点（A/B > 1 表示 A 更快；95% CI 为按 round 配对中位比值的 2000 次 bootstrap，seed=20261229）：

- **R10 恢复查表 CRC（r10_crc_table / r10_c99ref10）**：8/8 个布局×操作单元格显著提速（CI 下界 > 1），配对中位倍率 1.057×（YUVA420P encode）–1.281×（RGB24 decode），几何平均 1.140×；码流逐字节不变。按 1−1/ratio 计，bitwise CRC 占 R10 原版运行时间约 5.4%–21.9%（单元格中位约 10.0%）。
- **R10 相对 R9 的回退解释**：R10 原版（r10_c99ref10 / r09_c99ref）在 5/8 个单元格更慢：RGB24 encode 0.807×、RGB24 decode 0.866×、RGBA32 decode 0.857×、I420 encode 0.959×、I420 decode 0.912×；恢复查表 CRC 后，这 5 个单元格相对 R9 的倍率升至 1.007×、1.131×、1.064×、1.026×、1.024×，缺口闭合比例（(fixed−base)/(1−base)）103.5%–197.6%（中位 144.7%），修复后 8/8 单元格 ratio_median ≥ 1.000（其中 RGB24 encode 1.007× CI [0.893, 1.060] 与 I420 decode 1.024× CI [0.987, 1.070] 包含 1，为持平；其余 6 项显著快于 R9）。即本次实测中 R10 相对 R9 的回退可由“CRC 查表丢失”解释，恢复后无布局仍慢于 R9。
- **R14 恢复查表 CRC（r14_crc_table / r14_c99ref14）**：8/8 个单元格显著提速，配对中位倍率 1.077×（YUVA420P encode）–1.262×（RGB24 decode），几何平均 1.154×；按 1−1/ratio 计，bitwise CRC 占 R14 当前运行时间约 7.2%–20.8%（中位约 13.0%）。码流逐字节不变。
- **gap8 的压缩/速度性价比（r12_nogap / r12_c99ref12，仅 YUVA420P 码流不同）**：关闭 gap8 后 YUVA420P 编码吞吐 1.258×（CI [1.149, 1.318]，7/7 轮更快），即启用 gap8 的编码吞吐约为 nogap 的 0.795×（单位数据编码时间 +25.8%）；YUVA420P 解码吞吐比 0.925×（CI [0.905, 0.988]，r12 的 gap8 流 6/7 轮更快），即 gap8 码流解码吞吐约为 nogap 的 1.081×（+8.1%）。压缩侧：gap8 使 YUVA420P 码流从 nogap 的 385,226 B 降到 367,118 B（−18,108 B = −4.70%；bpp 0.6431→0.6129，−0.0302），折合每节省 1% 码流字节约增加 5.48% 编码时间。RGB24/RGBA32/I420 码流逐字节相同，倍率 0.978×–0.998× 属噪声/代码布局对照（其中 RGB24 encode 0.996× CI [0.968, 0.998] 仅略低于 1）。

## 5. 统计口径与限制

- **同 run 配对**：A/B 为同一 `round` 内 A 的 mbps 除以 B 的 mbps（mbps = raw_bytes×passes×1000/elapsed_ns，按布局全部 item 的 raw 字节计）；7 个 round 的比值取中位数；95% CI 为对 7 个配对比值做 2000 次有放回重采样（固定 seed 20261229）后取中位数 2.5%/97.5% percentile（线性插值，与 template/analyze.py 相同口径）。A 更快轮数指同一 round 内 A 的 mbps 严格大于 B 的轮数。逐项倍率/CI 见 `reports/ablation-deltas.md` 与 `results/ablation/pairwise.csv`；相对 upstream 的完整表见 `reports/ablation.md`。
- 7 个 round 的 bootstrap CI 只反映本次 run 内的抽样波动，不包含跨 run 方差；单次 run 的小幅差异（尤其 <约 10–20%）不宜过度解读。本 run loadavg 较低（0.41→0.89），但其他进程/内存带宽/频率噪声仍在。
- **r10_crc_table vs r10_c99ref10 / r14_crc_table vs r14_c99ref14**：只替换 CRC 函数，头文件其余部分与适配器配置相同、输出码流逐字节相同，因此配对倍率可直接归因于 CRC 查表实现（含 encode 与 decode 两处 CRC 调用；decode 只有校验 CRC，encode 只有计算 CRC）。
- **r10_crc_table / r09_c99ref**：R9 与 R10 容器、flags 与实现均不同（R9 legacy QNRG/QNA9/QNY9、I420 flags=7；R10 QNC2、I420 flags=0），该对比回答“改回查表 CRC 后 R10 相对 R9 是否仍慢/哪些布局仍慢”，不是纯 CRC 单变量对照；纯 CRC 归因以第一条配对为准。
- **r12_nogap vs r12_c99ref12**：只关闭 YUVA420P 编码的 gap8 候选；解码器代码未改，但输入码流字节数/内容在 YUVA420P 上不同，因此 YUVA420P decode 的任何差异反映的是“解码不同码流”而非解码器实现差异；RGB24/RGBA32/I420 码流逐字节相同，其 enc/dec 倍率可作为同代码路径的噪声/代码布局对照。I420 未受 gap8 影响（实测码流相同）。
- **bpp**：由 `stream_sizes.csv` 按插件×布局汇总：`stream_bytes×8/该布局全部 item 像素数`；包含头部与 CRC 尾。
- **硬件计数**：`perf_event_open` PERF_TYPE_HARDWARE instructions/cycles，exclude_kernel=1、exclude_hv=1，无 time_enabled/time_running 缩放；本 run hw_ok=448/448。instr/B、cycles/B 取 hw_ok=1 样本中位，包含计时窗口内 free/时钟/harness 开销，仅近似参考。
- **API 口径**：仅整图 public API；encode/decode 输出 buffer 在计时调用内 malloc/realloc，调用方 `qnb_free` 释放；不测预分配/流式/workspace 模式。上游插件为模板固定实现（upstream_qoy 含布局转换），与直接平面 raw 的 qoi-next 插件口径不同。
- 本报告全部性能与码流数字来自本次同 run 实测（`results/ablation/`）与 ignored 消融构建产物验证；未引用任何历史报告中的性能数字。无历史性能数字对照。
- 未改动 template/manifests/已有源码/其他组文件；未执行 git add/commit。新增文件仅位于 `research/qoi-next/bench-rounds/results/ablation/`、`reports/ablation*`、`adapters/ablation/` 与 ignored `bin/.../groups/ablation/`。
