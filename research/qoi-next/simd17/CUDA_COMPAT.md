# CUDA / SIMT 兼容性审计（simd17）

对象：c99ref16 线格式（QNC3 v1）与 pre_round17 v2 语法（HALF_FIXED）。消融在 `simd17/ablation/` 内对只读 `c99ref16/qoi_next.h` 文本派生变体，对 **14 manifests / 762 项**（总 raw 4,175,057,238 B）编码并回环解码，基线 1,162,703,497 B 与 c99ref16 `bytes_summary.json` 逐清单 ALL MATCH，全部变体回环 0 失败。原始结果见 [results/ablation_summary.txt](results/ablation_summary.txt)。

## 1. 字节消融结果

| 变体 | 总字节 | Δ 总字节（%） | 变化项 | I420 | YUVA420P | RGB24 | RGBA32 |
|---|---:|---:|---:|---:|---:|---:|---:|
| base（c99ref16 原样） | 1,162,703,497 | — | — | 690,873,806 | 26,431,401 | 398,712,404 | 46,685,886 |
| A：YUV 行首 LEFT 固定 0 | 1,162,757,866 | +54,369 (+0.0047%) | 421/762 | +52,940 (+0.0077%) | +1,429 (+0.0054%) | 0 (0.0000%) | 0 (0.0000%) |
| B：hflags=1 每 64 行 strip 复位 | 1,169,232,152 | +6,528,655 (+0.5615%) | 731/762 | +2,629,582 (+0.3806%) | +206,554 (+0.7815%) | +2,981,621 (+0.7478%) | +710,898 (+1.5227%) |
| A+B 合并 | 1,169,283,874 | +6,580,377 (+0.5660%) | 744/762 | +2,679,881 (+0.3879%) | +207,977 (+0.7869%) | +2,981,621 (+0.7478%) | +710,898 (+1.5227%) |

**口径**：
- **A（rowzero）**：YUV 平面每行行首（`gx==0`）的 LEFT 前驱固定为 0，不再读取上一行末样本（消除编码/解码中的 `yr0[-1]`、`ur[-1]`、`vr[-1]`、`ar0[-1]`）；行内 `gx>0` 仍用同一行前一组末样本；RGB/RGBA 的 `prev` 寄存器状态与字节流不受影响（delta 恒为 0）。
- **B（strip64）**：把 hflags 字节 bit0 定义为“每 64 行独立 strip”。每 strip 起始行复位 prev（YUV 各平面/A、RGB/RGBA 的 `prev={0,0,0,255}`）、复位 RGB 64 项 cache、关闭挂起 B2R 区与 run；截断 UP（strip 首行 `have_up=false`，YUV UP-run 禁止，A 子头 UP 禁止）；编码器在 strip 边界 flush YUV run 并截断 RGB kind=1/2 run（原可跨行最多 286/318 组），B2R 区不得跨 strip；解码端镜像上述状态并在 B2R 区校验禁止跨 strip。strip 内仍保留跨行 `[-1]` 前驱（即 B 不改 A 的行首规则）。
- **A+B**：在 B 之上再把 YUV strip 内 16 处跨行前驱条件改为行首 0，即“所有行行首 LEFT=0 + 每 64 行 strip 复位/截断 UP/run”。
- 只读保护：`c99ref16/qoi_next.h` 未修改（SHA-256 `b4ceaba4…f01f88f` 与冻结值一致）；变体头文件只在 `simd17/ablation/work/`，由 `make_variants.py` 每次重生成。

## 2. warp-cooperative / tile-parallel 映射（说明页）

**lane ↔ sample**：每个 warp 分成 2 个 16-lane 组（`lane = threadIdx.x & 15`，`width=16` shuffle），一组负责一个 16 样本块（YUV 的 Y0/Y1/U/V/A 块或 RGB/RGBA 颜色/A 块）；lane i 持有样本 i。块级可加性允许同一宏组内 4~6 个块并行（不同 lane 组/不同 warp），只有在宏组头解析与 `prev` 传递处按 raster 顺序串行。

**LEFT 残差（编码）**：`pred = __shfl_up_sync(0xffffffffu, s, 1, 16)`，`lane==0` 用 `prev`（上一块末样本；行首/strip 首为 0，见 §1A），`d = s - pred`（mod 256）。**LEFT 重建（解码，4 步前缀和）**：
```cuda
unsigned lane = threadIdx.x & 15u;
unsigned x = (unsigned)d[lane];
#pragma unroll
for (int off = 1; off < 16; off <<= 1) {
    unsigned up = __shfl_up_sync(0xffffffffu, x, off, 16);
    if (lane >= (unsigned)off) x += up;   /* 无符号 32 位加，末尾截断为 uint8 */
}
unsigned s = (unsigned char)(x + prev);    /* prev 在 warp 内广播；结果写回 lane */
```
这对应 AVX2/NEON 的 `vpslldq/vpaddb ×4` 与 `ext/add ×4`，20 行内即可实现，已验证见 §4。**UP** 无 shuffle：`d = s - up` / `s = d + up`，`up` 指向上一行同列（同 strip；strip 首行 `have_up=false` 即截断）。**FIXED 打包/解包**：lane i 得到 `(d_i + bias) & (2^w-1)`；16 lane 打包可用两次 8-lane 归约：`w=1` 用 `__ballot_sync` 直接得 8-bit 字节，`w=2..8` 用 `__shfl_down_sync` 移位 OR（或每 lane 产出 64-bit 片段后 warp 前缀 OR），由 lane 0/8 写 `w` 字节；解包反向用 `__shfl_sync` 广播 packed 字与移位掩码。**HALF_FIXED** 即两个 `width=8` 的独立 8-lane 组，头字节 `w0|(w1<<4)` 由 lane 0 写，两半各自 bias/位宽/零半块。

**RGB/RGBA 16px**：16 lane 各读 1 个像素的 3/4 字节（RGB 48 B / RGBA 64 B 连续段；可用每 4 lane 一次 16 B 合并加载 + shuffle 拆分以改善合并访存），寄存器内算 `R' = R - G`、`G = G`、`B' = B - G`，A 原样；每 lane 写 3/4 通道平面字节（或先 warp 内转置后合并写）。这与 AVX2 3×3 shuffle / NEON `ld3/ld4` 批变换逐字节一致（等价性已对拍）。

**cache 归属**：QOI 风格 64×RGBA cache（hash `(3R+5G+7B+11A)&63`）按 raster 顺序更新（每个 B2R 区 op、每个普通组末像素、RGBA sub0 逐像素）。tile-parallel 只按 **strip（64 行）分块**：每个 CTA 拥有其 strip 的私有 cache（shared memory 256 B，strip 内从全零开始），strip 之间不共享；warp 内块之间必须按 raster 顺序更新 cache，因为 B2R 区/像素 cache 命中依赖前面所有组。若需 strip 内再按 2D tile 切分，需为 tile 起点从 strip 起点重放或携带 cache 快照（当前未消融，不建议首版）。

**run 截断**：YUV kind=1/2 run、RGB kind=1/2 zero-run、B2R 区/挂起 RUN 均可跨行；open 的行格式中它们在 GPU 上会形成跨 tile 的全局串行依赖。采用 hflags strip 位后，编码器在每个 strip 边界 flush（`qn_flush_run`/`QN_RQ_CLOSE`）并把 run 扫描限制在 `(y>>6)` 范围内，B2R 区不得跨 strip；解码器在 strip 首行禁止 UP-run（`gy%32==0` 时 `qn_fill_run` 返回错误）并在 B2R 目标组累加时校验 `(ry>>6)==(y>>6)`。这样每个 strip 的 token 流自洽，一个 CTA/warp-group 可完整解码该 strip（grid = `ceil(height/64)` 个 strip，可再按宽 32 宏组划分 CTA 内 warp），run 计数不能跨 strip 合并——其字节代价已在 §1 量化（+0.56% 总，最差 RGBA +1.52%）。

**A 与 B 的作用**：A 消除 YUV 行首跨行 `[-1]` 指针（负索引在 GPU 边界/tile 切割处不安全，也与 16-lane 块边界无关），使每行起点是明确的 0 常量；B 提供 strip 级独立状态，使 grid 可沿 64 行条带并行并让 cache/run 归属单一 CTA。仅 A 也可做“每行并行 + 行内串行”的 warp 解码，但帧级 cache/run 仍需全局串行。

## 3. 结论：哪些可合入 v2、代价多少

1. **建议合入 A（行首 LEFT 固定 0）**：总字节 **+0.0047%**（+54,369 B / 1.1627 GB），I420 +0.0077%、YUVA +0.0054%、RGB/RGBA 0；收益是直接去掉 YUV 跨行负索引、简化 SIMT 边界并让每行起始状态常量 0，代价在噪声级且 762 项回环 0 失败。需在 spec 第 2 页写明“每平面每行首个样本 LEFT 前驱为 0”，参考实现同步修改行首 `prev` 口径（变体 A 已给可编译补丁）。
2. **B（hflags bit0 = 每 64 行 strip）可选合入**：总字节 **+0.5615%**（+6,528,655 B）；分布局 RGB24 +0.7478%、RGBA32 +1.5227%（略高于 pre_round17 预期 <1.5% 上沿）、I420 +0.3806%、YUVA420P +0.7815%。若需要 CUDA/tile 级并行（strip 级 cache/run 归属、截断跨行依赖）建议合入，并在头 hflags 定义 bit0、在规范中写明 strip 起点状态复位、UP 截断、run/区不得跨 strip 及解码器拒绝规则；若仅需消除跨行负索引则 A 足够、可不付这 0.56%。
3. **A+B 合并**代价 +0.5660%（I420 +0.3879%、YUVA +0.7869%、RGB/RGBA 同 B），无叠加惩罚；若同时采用两项建议一起定义（strip 首行本来就是行首 0，rules 更简单）。
4. **不做的事**：不建议在未做 strip 复位前把 cache/run 跨 strip 并行；不建议为 GPU 增加每 16 行更细复位（未测，预计字节代价更大）；RGB/RGBA 行首无需模仿 YUV 的 `[-1]` 规则（其 prev 已在寄存器中，无跨行指针读），保持现状即可。

## 4. CUDA 工具链与最小冒烟

- **WSL**：`which nvcc` 缺失（无 `/usr/local/cuda*`）；`libcuda.so.1` 与 `/dev/dxg` 存在，可用 driver API 执行 PTX（沿用 cuda 轮已验证路径）。
- **Windows nvcc**：CUDA 13.3.73（`C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA\v13.3\bin\nvcc.exe`），与 MSVC 14.52.37025（VS 18）组合编译 [kernels/qn_cuda_smoke.cu](kernels/qn_cuda_smoke.cu) 失败：`yvals_core.h(917): error: static assertion failed with "error STL1002: Unexpected compiler version, expected CUDA 13.4 or newer."`（退出 1，日志 [results/nvcc_smoke.log](results/nvcc_smoke.log)）。
- **LLVM clang++ 22.1.8 CUDA 模式**（`C:\Program Files\LLVM\bin\clang++.exe`）成功：`-x cuda --cuda-path=<CUDA 13.3> --cuda-gpu-arch=sm_75 --cuda-device-only -S` 生成 12,093 B PTX（含 `__shfl_up_sync` weak 声明），仅有一条 CUDA 头版本警告（CUDA 13.3 > clang 已知 12.9）。
- **GPU 执行**：通过 WSL `libcuda.so.1` 的 `cuModuleLoadData` + `cuLaunchKernel` 在 RTX 2080 Ti（驱动 13050）上运行 `qn_left_prefix16`（32 lane = 2 个 16-lane 组，输入 32 字节 + prev=0x7F），输出与期望 32 字节 **mismatches=0**，见 [results/cuda_ptx_run.txt](results/cuda_ptx_run.txt) 与 [tools/run_ptx_probe.py](tools/run_ptx_probe.py)。这是**功能冒烟**，不是性能测量。
- 复现：见 [REPORT.md](REPORT.md) §9；CUDA PTX 命令在 Windows PowerShell 执行，`tools/run_cuda_smoke.sh` 在 WSL 执行。