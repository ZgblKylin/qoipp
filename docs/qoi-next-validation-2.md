# QOI Next 下一阶段验证与 CUDA 适配评估

本报告承接 [qoi-next-evaluation.md](qoi-next-evaluation.md)，记录 2026-12-25 围绕 2,000–4,000 MP/s 与 6–7 bpp 同一实现达标、非 DIFF4 热路径、RGB 路线以及 CUDA 适配可行性的验证。证据分别位于 [research/qoi-next/cuda/REPORT.md](../research/qoi-next/cuda/REPORT.md)、[hotpath/REPORT.md](../research/qoi-next/hotpath/REPORT.md)、[tiers-fast/REPORT.md](../research/qoi-next/tiers-fast/REPORT.md)、[rgb-route/REPORT.md](../research/qoi-next/rgb-route/REPORT.md)，总索引见 [research/qoi-next/README.md](../research/qoi-next/README.md)。

## 结论摘要

- **CUDA 在本机可用，但编译路径有约束**。Windows 原生可运行 CUDA：RTX 2080 Ti（sm_75、68 SM、11.8 GB）驱动 621.24 / CUDA UMD 13.5；但 CUDA 13.3 `nvcc` 与唯一 MSVC（VS 18 / cl 19.52）组合时 `cudafe++` 访问冲突崩溃，13.1/13.0/11.5 又不支持 VS 18。可行路径是 **LLVM clang++ 22.1.8 的 CUDA 模式 + CUDA 13.3 头/库**（`-x cuda --cuda-path=... --cuda-gpu-arch=sm_75 -lcudart`）；saxpy 冒烟 kernel 实测通过（0.025–0.030 ms / 100 次，0 mismatch）。WSL 侧没有 `nvcc`/CUDA toolkit，`sudo` 需密码；但 `/dev/dxg`、`libcuda.so.1` 可见设备（`cuInit=0`，1 设备，cc 7.5）。已验证 **Windows clang 生成 device-only PTX，WSL 经 `cuModuleLoadData`/`cuLaunchKernel` 实际执行且正确**；WSL 本地编译 CUDA 源码需另行安装 toolkit（需用户授权/密码）。
- **CUDA 结果取决于行偏移来源和 CPU 对照实现**。在 4:2:0、无 alpha、单 Slice、无字典、LEFT、完整块下，`photo/nv12` 的 CTA-row 解码耗时 48.7 µs，`win_img28/nv12` 的 chains 解码耗时 447 µs。计入压缩码流上传、紧凑化解析和同步，输出留在显存，两者分别为 429.3 µs 和 2.30 ms。Windows CPU `qnfast` 解码后上传原图分别为 494.2 µs 和 10.06 ms。外部提供行偏移时 GPU 路径分别为 198.8 µs 和 1.34 ms。尚未与 `qnhot` 同机同构建对照，也未计入模型推理。
- **CUDA 的结论边界很明确**：以上只覆盖 dict=none；direct（FNV 每块 16 轮串行哈希、帧级共享写后读）与 FIFO（共享写指针与槽历史）都破坏按行/链并行，均未实现、未实测，不能从 dict=none 外推。Slice 重启点是 GPU 路径的一等候选：它同时消除跨 Slice 的全局解析并让字典状态局部化；局部 Tag 分离也因把逐块串行解析变成批级定位而值得在 GPU 上实测。多档位、RGB、alpha、短尾、奇数尺寸和跨通道变换未进入 CUDA 原型。
- **CPU 热路径改善了整帧解码，direct/FIFO 的成绩包含可回退优化**。把 RUN/RAW/INDEX/DIFF2 内联进 SIMD 主循环（并增加无 INDEX 流的乐观字典省略、遇到 INDEX 回退）后，25-sample×3 轮中位：photo/nv12 的 direct/FIFO/none 从 954/2641/3262 提升到 **3499/3584/3555 MP/s**；UI/nv12 从 2074/2417/2456 到 **6245/6683/6958**；noise/nv12 到 **4276/4098/4077**；真实 win_img28/nv12 为 **948/1885/2146**（i420 none 2428，win_img0 nv12 none 2302）。**真实 4K 只有 none 在各场景都超过 2 G（2.15–2.43 G）；FIFO 约 1.88–2.00 G，direct 仍约 0.95–1.02 G**（真实/UI 含 INDEX，无法省略 FNV 写入；FNV 串行 `imul` 理论约 1 G 上限）。真实 4K 剩余瓶颈为混合标签分支失败约 0.20–0.31 miss/块（粗估占 TSC 18–29%）与 4K 工作集超过 L2。
- **多档位在同实现中确实把码率从 7.128 降到 6.508 bpp，但速度未稳定达到 2–4 G**。专用 tiers-fast 实现（与 prototype 基线用 flags 明确区分）在生成 photo/nv12 上产出 **852,996 B = 6.507843 bpp（含 32 B 头）**，档位计数 T2 264 / T3 27,827 / T4 63,888 / T5 4,277 / T6 0 / RAW 2,048，与 E2b 模型逐项一致；真实 win_img28 420 为 **4.7043 bpp**（base 5.4585），UI 略降。但 `tier-simd-none` 在 photo/nv12 三次运行为 **1629.5 / 1951.6 / 1840.9 MP/s**，i420 为 **2016.1 / 1803.5 / 1962.9**；FIFO 约 1.64–1.81 G，direct 0.66–0.73 G。因此“同一配置同时达到 6–7 bpp 与 2,000–4,000 MP/s”**目前不能记为稳健达标**：码率达成，吞吐约在 2 G 下沿且多数运行低于它。
- **多档位的代价可量化**：同一实现仅启用 {2,4}（7.128 bpp）时 none 为 2.22–2.63 G；打开 {3,5,6} 后 bpp −0.620（−8.7%），速度下降约 **20–25%**，`instr/B` 2.92–2.97→3.99–4.05，branch-miss/B 0.0039→0.0083（约 2.1×）。其中既有 DIFF3/5/6 解包与分支，也有代码体积/寄存器压力（即便只启用 {2,4} 也多 20–25% 指令）。下一轮将共享标签、精简档位和内联调度分开测量。
- **RGB/RGBA 暂时保留独立 QOI 对照**。平色透明 sprite/icon/text 的 QOI 为 1.219/0.850/1.839 bpp，块编码为 2.354/5.467/2.048 bpp。透明渐变上块编码占优。跨通道变换、FIFO 与多档位的组合在三张真实图中的两张上预计更小，尚无同一实现的吞吐数据。帧级双模式预计需 1,000–1,100 行，超出 800 行预算，暂缓纳入格式。
- **下一轮先比较 YUV 候选**。`photo/nv12` 目标是同一配置达到 6–7 bpp 和 2,000–4,000 MP/s。按生成图复算，保留 2/4 bit、每 6 块共享标签预计为 6.687 bpp，吞吐未知。候选与复算方法见[第三轮验证](../research/qoi-next/PLAN.md#第三轮验证)。

## 1. CUDA 环境与可用路径

详细探测记录见 [cuda/REPORT.md](../research/qoi-next/cuda/REPORT.md) 与 `cuda/results/env_*` 输出。

| 项目 | Windows native | WSL2 |
|---|---|---|
| GPU / 驱动 | RTX 2080 Ti，sm_75，68 SM，11,810,701,312 B；驱动 621.24，CUDA UMD 13.5 | 同 GPU，`/dev/dxg` + `/usr/lib/wsl/lib/libcuda.so.1`；driver API 报告 13050，cc 7.5，68 SM，显存相同 |
| 编译器 | CUDA Toolkit 11.5/13.0/13.1/13.3 存在；`nvcc` 13.3 与 VS18 MSVC 14.52 编译崩溃（cudafe++ 0xC0000005），旧 nvcc 不支持 VS18，`-ccbin clang-cl` 报 Host compiler targets unsupported OS | 无 `nvcc`、无 `/usr/local/cuda*`；无 sudo（需密码），未安装 toolkit |
| 已实测路径 | **LLVM clang++ 22.1.8 CUDA 模式 + CUDA 13.3 头/库**；仅 warning “CUDA version newer than 12.9” | 用 Windows clang 生成 device-only PTX（`--cuda-device-only --cuda-gpu-arch=sm_75 -S`），WSL `ctypes` + libcuda `cuModuleLoadData`/`cuLaunchKernel` 执行；wsl_smoke(n=1024) 0 mismatch |
| 结论 | 可完整编译、链接、运行自定义 CUDA kernel，所有 QOI Next 基准在此测量 | 可运行 Windows 编好的 PTX/cubin；不能本地编译 CUDA 源码 |

最小验证：`smoke_kernel.cu` saxpy n=1,048,576（4096×256）100 次事件计时平均 0.025–0.030 ms，mismatches=0，`SMOKE_RESULT: PASS`。如需在 WSL 内本地编译 CUDA，需用户提供 sudo 安装 toolkit 或接受跨编译流程。

## 2. QOI Next CUDA 解码原型与性能

原型只接受固定 4:2:0、alpha=0、单 Slice、dict=none、DIFF2=1、LEFT、W%32==0 且 H 偶数的完整块流（无短尾/INDEX），码流由冻结 prototype `qn_encode` 生成。实现三个 kernel（thread-per-row、chain、CTA-per-row 共享内存）和两条 GPU 行偏移解析（全位置跳跃、紧凑化）及 host 行偏移路径；4 个场景两轮 25-sample 均与 raw/CPU 逐字节一致（verify PASS）。数据见 [cuda/results/SUMMARY.md](../research/qoi-next/cuda/results/SUMMARY.md) 与 `cuda_bench*.json`。

### 2.1 photo/nv12（1024×1024，码流 934,312 B，7.1282 bpp）

25 样本中位 µs；括号为第二轮。吞吐按 1024² 像素折算。

| 路径 | 中位 µs | MP/s（主/重复） | 说明 |
|---|---:|---:|---|
| CPU fastpath SIMD none | 467.1（322.8） | 2244.9（3248） | Windows 原生 clang++，未绑核 |
| CPU fastpath scalar none | 917.3（932.0） | 1143 | |
| host 行解析 | 271.3（287.2） | 3864.7 | 串行预处理；若预先给定可省 |
| kernel rows | 196.8（197.9） | 5327.8 | thread-per-row |
| kernel chains | 102.4（103.2） | 10236.8 | 按行链并行 |
| kernel CTA-row | 48.7（48.7） | **21521** | 每行 CTA；kernel-only |
| GPU 解析（全位置） | 337.9（279.4） | 3103.0 | 8–20 个小 kernel/layer |
| GPU 解析（紧凑化） | 246.6（219.8） | 4252.5 | |
| H2D 码流 / H2D 原图 / D2H 输出 | 82.8 / 128.0 / 130.9 | — | pinned host，约 11–12.5 GB/s |
| 外部行偏移 + CTA，留显存 | 198.8（174.3） | **5274.5（6021）** | 容器/索引提供行起点；含上传+解码 |
| GPU 解析（紧凑化）+ CTA，留显存 | 429.3（369.5） | **2442.5（2843）** | 含候选数回读及主机同步 |
| host 解析 + CTA，留显存 | 459.5（466.0） | 2282.0 | |
| CPU 解码 → H2D 原图，留显存 | 494.2（637.9） | 2121.8（1640） | 对照路径 |
| 含 D2H 回读 | 1010.6（1011.1） | 1037.6 | 全位置解析 + rows，单独路径 |

### 2.2 真实 win_img28（3840×2400，码流 6,288,156 B，5.4585 bpp）

| 路径 | nv12 主（重复）µs | nv12 MP/s | i420 主（重复）µs | 说明 |
|---|---:|---:|---:|---|
| CPU fastpath SIMD none | 8921.3（9213.7） | 1033（1001） | 8996.9（9407.7） | 同输入 baseline |
| kernel chains | 447.3（437.2） | 20603 | 455.4（455.7） | kernel-only |
| kernel CTA-row | 691.8（687.1） | 13321 | 636.9（—） | |
| GPU 解析（紧凑化） | 1033.6（1109.0） | — | 1129.1（1211.9） | 解析成本随码流增长 |
| 外部行偏移 + CTA，留显存 | 1339.8（1297.4） | 6878.6 | 1324.9（1252.9） | 容器索引理想路径 |
| 紧凑化解析 + chains，留显存 | 2299.0（2165.9） | **4008.7（4258）** | 2153.2（2220.4） | 含候选数回读及主机同步 |
| host 解析 + CTA，留显存 | 4021.3（4175.6） | 2291.8 | 3864.3 | |
| CPU 解码 → H2D 原图，留显存 | 10060.2（10620.7） | 916（870） | 9853.7（10236.2） | 对照 |
| 含 D2H 回读 | 5519.6（5290.2） | 1669.7 | 5622.5 | 全位置解析 + rows，单独路径 |

photo/i420 趋势相同：kernel CTA-row 30.7 µs（34.2 G），紧凑化解析+CTA 留显存 368.6 µs（2.84 G），CPU 解码→H2D 528.1 µs（1.99 G）；外部行偏移+CTA 171.3 µs（6.12 G）。关键观察：

- **解析成本**。两张图的最快解码 kernel 约 20–34 Gpixel/s。单 Slice 还需计算行偏移，紧凑化解析在 photo 上约 0.25 ms，在 win_img28 上约 1.0–1.1 ms。该路径[回读候选数并同步主机](../research/qoi-next/cuda/qn_cuda_bench.cu#L843)，表中已计入这部分开销。
- **CPU 对照**。`win_img28/nv12` 两轮 4.4–4.9× 的加速比仅相对 [Windows `qnfast` 解码后上传](../research/qoi-next/cuda/qn_cuda_bench.cu#L708)。在独立的 [WSL 同轮测试](../research/qoi-next/hotpath/results/SUMMARY.md#L77)中，`qnhot` 无字典解码为 2,146 MP/s，`qnfast` 为 1,011 MP/s。两套测试的编译器、计时范围和运行环境不同，不能用 WSL 吞吐换算新版 CPU 的端到端加速比。
- **D2H 回读**。[回读测试](../research/qoi-next/cuda/qn_cuda_bench.cu#L1141)使用全位置解析、rows kernel 和普通主机内存。[留显存的快速路径](../research/qoi-next/cuda/qn_cuda_bench.cu#L1075)使用紧凑化解析、CTA 或 chains 和页锁定输入。两行耗时之差不能归因于 D2H。单独测得的页锁定 D2H 中位数为 photo/NV12 130.9 µs、win_img28/NV12 1,175.5 µs。
- **工作显存**。按[分配代码](../research/qoi-next/cuda/qn_cuda_bench.cu#L764)复算，win_img28 的每组行有 720 块，跳表 10 层。`levels`、`rowjump`、`map`、`list` 合计申请 `(10 + 3) × (6288156 − 32 + 1) × 4` B，约 **311.8 MiB**，解码输出另占 13.2 MiB。这是当前基准预分配的空间，紧凑化路径也复用这些缓冲区。外部索引路径可单独测量省去跳表后的峰值。
- **GPU 适配建议**：(a) 把 Slice/容器行偏移做成 GPU 一等入口，索引由压缩容器/编码器生成；(b) 评测局部 Tag 分离（批标签+前缀和）以替代逐块解析，并测试多档位；(c) 字典若保留，按 Slice 内顺序 CTA + 共享内存实现，并比较 FIFO / 便宜哈希 / 帧级 none；(d) 合并解析 kernel 或使用 cooperative launch；(e) 补齐 alpha/RGB/奇数尺寸/短尾/多档位/变换的正确性。

## 3. CPU 非 DIFF4 热路径（hotpath）

实现见 [hotpath/REPORT.md](../research/qoi-next/hotpath/REPORT.md)：从 fastpath 复制出 `qnhot`，将满块 RUN/RAW/INDEX/DIFF2/DIFF4 全部内联进 SIMD 主循环，DIFF2 用 SSE2 旋转置位+前缀和，DIFF4 结果寄存器直接进字典写；第二版对无 INDEX 的流乐观省略字典写入，遇 INDEX 回退普通模式重跑。保持 direct/FIFO/none 语义与 fastpath/prototype 逐字节一致。`hotpath_test` 61,443 checks / 0 failures（含 14 尺寸×3 布局×3 pattern×3 dict×3 unpack、真实图、容量/错误、截断+单 bit 变异 fuzz）。

**单遍约束**。[完整 4:2:0 SIMD 循环](../research/qoi-next/hotpath/qn_hot_decode.hpp#L790)对 direct/FIFO 先跳过字典写入，首次遇到 INDEX 时回到载荷开头，重置状态并重写输出。首次 INDEX 接近帧尾时，可能接近解码两遍。下表 direct/FIFO 对应可回退的整帧接口，不能用来证明不可回退输入或已交付输出的流式性能。none 不走重跑分支。

CPU2、`g++ -O2 -std=c++14 -DNDEBUG`（SSE2）、25 样本、3 轮中位（loadavg 2.18→1.95；各轮在 `results/`）：

| 场景 | fast direct→hot | fast FIFO→hot | fast none→hot | hot instr/B（none） |
|---|---:|---:|---:|---:|
| photo/nv12 | 954→**3499** (3.67×) | 2641→**3584** (1.36×) | 3262→**3555** (1.09×) | 2.43 |
| photo/i420 | 1004→**3752** | 2889→**3575** | 3378→**3733** | 2.36 |
| ui/nv12 | 2074→**6245** (3.01×) | 2417→**6683** | 2456→**6958** | 1.13 |
| noise/nv12 | 835→**4276** (5.12×) | 1870→**4098** | 1953→**4077** | 1.84 |
| real win_img28/nv12 | 633→**948** (1.50×) | 967→**1885** (1.95×) | 1011→**2146** (2.12×) | 2.51 |
| real win_img28/i420 | 642→**974** | 983→**1969** | 1019→**2428** | 2.44 |
| real win_img0/nv12 | 484→**1022** (2.11×) | 650→**2002** (3.08×) | 712→**2302** (3.23×) | 2.80 |

对照基线（三轮中位）：photo/nv12 LZ4 6926 MP/s、qoypp 574、memcpy 20126；real win_img28/nv12 LZ4 1892、qoypp 479、memcpy 8255。结论：**UI、photo、noise 在 hot 路径下三种字典模式都达到或超过 2–4 G**（UI 6.2–7.0 G、noise 4.1–4.3 G、photo 3.5–3.8 G）。**真实 4K 只有 none 稳定超过 2 G**（2.15–2.43 G），FIFO 约 1.88–2.00 G（刚低于/擦下沿），direct 0.95–1.02 G。hot 对 direct 的大幅改善在无 INDEX 的 photo/noise 上来自无 INDEX 流乐观省略哈希写入；含 INDEX 的真实/UI 仍受 FNV 串行依赖限制，不能把 photo 的 direct 3.5 G 外推到真实图。真实图剩余瓶颈：混合标签分支失败约 0.20–0.31 miss/块（粗估占 TSC 18–29%）与 4K 工作集超过 L2。

## 4. 多档位 {2,3,4,5,6}+RAW 同实现验证（tiers-fast）

实现与完整表见 [tiers-fast/REPORT.md](../research/qoi-next/tiers-fast/REPORT.md)。实验码流在 32 B 头用 flags bit10（0x400）与 prototype 基线区分，标签 0x00 RUN、0x01 DIFF2、0x06 DIFF3、0x02 DIFF4、0x07 DIFF5、0x08 DIFF6、0x03 RAW、0x40–0x7F INDEX；每样本 b 位补码 LSB-first 打包。`tier_codec_test` 9925 checks / 0 failures；E2b 交叉校验 14 条 none 流的载荷总字节数和各档位块数一致；{2,4} 策略 payload 与 prototype none/direct/FIFO 逐字节相同。

| 场景（dict=none，contains 32 B header） | bpp | T2/T3/T4/T5/T6/RAW 块数 |
|---|---:|---|
| 生成 photo/nv12、i420 | **6.5078**（基线 7.1282） | 264 / 27827 / 63888 / 4277 / 0 / 2048 |
| 生成 photo/rgb24 | 14.0312（基线 15.1572） | 0 / 1856 / 167604 / 23788 / 288 / 3072 |
| 真实 win_img28 i420/nv12 | **4.7043**（基线 5.4585；FIFO 4.6436、direct 4.6496） | 261337 / 262671 / 113108 / 38499 / 28107 / 19178 |
| UI/nv12 | none 2.1826、direct 0.9499、FIFO 0.7537（基线 2.3135/0.9636/0.7543） | — |

性能（g++ -O2 SSE2，CPU1，25/25/51 样本三次运行；主运行 loadavg 0.88→0.94）：

| 场景/实现 | 三次 MP/s | 结论 |
|---|---:|---|
| photo/nv12 tier-simd-none | 1629.5 / 1951.6 / 1840.9 | 均值约 1807，低于 2 G |
| photo/nv12 tier-simd-fifo | 1784.5 / 1808.5 / 1775.7 | 均值约 1790 |
| photo/nv12 tier-simd-direct | 约 0.66–0.73 G | FNV 限制 |
| photo/i420 tier-simd-none | 2016.1 / 1803.5 / 1962.9 | 仅一次擦到 2 G |
| 同次 fastpath none（photo/nv12 / i420） | 3249/2957/2908，3458/3139/3129 | tier 约为其 0.50–0.66× |
| 同实现 tier-base-simd-none（仅 {2,4}，7.1282 bpp，nv12） | 均值约 2320 | 多档位提速代价约 20–25% |
| 其他场景 tier-simd-none | ui 1084、noise 976、win_img28/nv12 963、i420 904、rgb24 503 | 均未达 2 G；UI FIFO 标量/SWAR 2.45–2.47 G、noise 标量 none 2.18 G |

编码附：tier-enc-none photo/nv12 为 1435 MP/s（6.508 bpp），tier-enc-direct 644，tier-enc-fifo 仅 172（线性 64 槽扫描，尚未优化）。

**判定**。多档位实测达到 6–7 bpp，未稳定达到 2,000 MP/s。正式构建[默认使用 dispatch=1](../research/qoi-next/tiers-fast/qn_tier_decode.hpp#L493)，DIFF4 和 DIFF3 都已内联，均使用 SIMD 前缀和还原。[12 样本消融](../research/qoi-next/tiers-fast/REPORT.md#L273)中，仅内联 DIFF4、内联 DIFF4+DIFF3、五档全内联、五档内联并共享尾部分别为 1,545、2,038、1,823、1,974 MP/s。小样本不足以确认稳定达标。下一轮保留默认调度作对照，分别测量精简位宽、内联其他标签和共享解包尾部的影响。

## 5. RGB 路线评估（rgb-route）

详见 [rgb-route/REPORT.md](../research/qoi-next/rgb-route/REPORT.md)。关键证据：

- **QOI 消融**：完整 QOI 15/15 用例与 qoi.h 逐字节一致。UI `ui_3ch` 关闭 RUN 后 bpp 0.195→8.000、关闭 INDEX→0.292、bare 8.097；真实 win_img0 关 RUN 5.795→9.237；win_img28 关 RUN→9.644、关 INDEX→9.410；生成 photo/noise/alpha 消融≈0。说明像素级 RUN/INDEX 是 UI/平色/少色图的优势来源，不是所有内容。
- **合成透明夹具**：平色透明 sprite/icon/text QOI 1.219/0.850/1.839 对块 2.354/5.467/2.048；半透明渐变 ramp 块 6.876 对 QOI 33.128（alpha 渐变利块）。
- **组合字节模型**（cross × dict × tiers；99/99 与既有 stats 校验通过，仅外推）：最优真实 RGB 块 6.996/7.587/13.656（cross+FIFO+d），win_img0 QOI 5.795 仍小 17.2%，win_img28 块 7.587 比 QOI 8.295 小 8.5%，win_img50 块 13.656 比 QOI 13.929 小 2.0%；UI/平色仍 QOI 大胜。该组合未同实现实测，吞吐未知。
- **待验证方案**。帧级双模式可以让调用方显式选择像素或块编码。先用独立 QOI 比较 RGB/RGBA，再验证块编码组合的实际码率与吞吐。选择策略需满足单遍约束，不以整帧试编两次取小作为达标依据。
- **预算**：QOI 参考 encode 111 + decode 90 + defs 41 = 242 代码行；接入 32 B 头净增约 220–290 行；块模式裁剪估算已 700–800 行，双模式总计约 **1000–1100 行**，超 800 行预算 25–38%。需要 lead/产品裁定放宽预算或删块特性。

## 6. 下一轮优先级与待办

1. 先按[第三轮验证](../research/qoi-next/PLAN.md#第三轮验证)测 6 块共享标签、{2,3,4} 和 {2,4,5}，保留 2/4 bit 与完整多档位作对照。记录同一配置的码率、编码成本、解码中位数与 P95。
2. 在严格单遍路径复核字典写入、整组 RAW 和真实样本表现。保持独立 QOI 对照和原参考实现行数预算。
3. 用筛选后的候选复测 Slice、局部 Tag 分离、CUDA 与 ARM 实机。CUDA 补同构建的 CPU hotpath、索引开销、峰值显存及完整推理流程。

## 7. 局限

- CUDA 原型仅支持固定 4:2:0、alpha=0、单 Slice、dict=none、LEFT、完整块（W%32==0、H 偶数），无短尾/INDEX/RGB/多档位/变换/2D 预测器；所有 CUDA 性能为 Windows native RTX 2080 Ti 结果，WSL 只验证了 PTX 驱动 API 冒烟，未做 WSL CUDA 端到端基准。GPU 端到端时间含 WDDM 提交/同步；两轮样本有 1–3× p95 抖动（共享桌面/其他工作流），报告给出两轮中位。
- hotpath 为 WSL2 CPU2、GCC 16.2.1 -O2 SSE2；3 轮 loadavg 1.95–2.18，轮间 ±10–20%；绝对吞吐仅同机同条件比较。direct/FIFO 的整帧重跑限制见第 3 节。
- tiers-fast 为独立实验码流（flags bit10 区分），只支持 alpha=0、RGB24/I420/NV12、单 Slice、LEFT；未合并 hotpath 优化；多档位性能仅三次 25/25/51 样本，有约 ±10% 波动；6 bit 在 photo 上零块，但在 alpha/真实 win_img28 上有效。
- RGB 组合模型是字节成本模型（无同实现编解码/吞吐实测）；真实 UI/透明素材不足（仅 3 张壁纸+合成夹具）；QOI 参考行数来自 qoi.h 文件统计，双模式参考行数为估算。
- 所有结果来自单机 i9-9900K + RTX 2080 Ti + WSL2；未在目标 Xeon/AArch64/其它 GPU 上验证；未做最终规范/两页 PDF/独立解码器互操作。

## 8. 证据与复跑入口

- 索引：[research/qoi-next/README.md](../research/qoi-next/README.md)
- CUDA：[cuda/REPORT.md](../research/qoi-next/cuda/REPORT.md)、`cuda/run_all.ps1`、`cuda/results/`（`cuda_bench.json`、`cuda_bench_repeat.json`、`SUMMARY.md`、`manifest.json`、环境输出）
- hotpath：[hotpath/REPORT.md](../research/qoi-next/hotpath/REPORT.md)、`hotpath/build.sh`、`hotpath/run_all.sh`、`hotpath/results/`（三轮 JSON、SUMMARY.md）
- tiers：[tiers-fast/REPORT.md](../research/qoi-next/tiers-fast/REPORT.md)、`tiers-fast/run_all.sh`、`tiers-fast/results/`（bench_tiers*.json/csv/md、ablation_dispatch*.json、e2b_crosscheck.json）
- RGB：[rgb-route/REPORT.md](../research/qoi-next/rgb-route/REPORT.md)、`rgb-route/run_experiments.sh`、`rgb-route/results/`（TABLES.md、CSV）
- 上轮基线：[qoi-next-evaluation.md](qoi-next-evaluation.md)、[research/qoi-next/README.md](../research/qoi-next/README.md)
