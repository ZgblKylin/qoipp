# QOI Next E+ 冻结发布包（第22轮 release22）

本目录是 QOI Next 最终封板的 **E+ 分层双标准** 发布包：只复制、整理已冻结的参考头、
规范 PDF 与独立 Python 解码器，**未修改任何实现/规范**。冻结时间与逐文件 SHA 见
[RELEASE_INFO.json](RELEASE_INFO.json)，打包范围与校验记录见 [REPORT.md](REPORT.md)。

> **验收状态如实声明**：本包**不是** gate 通过声明。第22轮正式静默 gate 判定为
> **FAIL_POINT（未通过，FAIL）**，详见 [gate22/REPORT.md](../gate22/REPORT.md)。
> 所有冻结实现、规范与数据保持原样；失败项如实保留，未放宽门槛或修改预注册规则。

## 1. 目录结构（E+）

| 路径 | 角色 |
|---|---|
| `core/` | **主标准 QP v1**：4:4:4 统一 Trait 核（2 头 + 规范 md/pdf + 独立 Python 解码器） |
| `ext_yuv/` | **可选扩展 QNC4 v1**：4:2:0/4:2:2 共用采样 Trait 块核（1 头 + 独立规范 md/pdf + 独立 Python 解码器） |
| `README.md` | 本文件 |
| `REPORT.md` | 打包范围、校验与未包含项 |
| `RELEASE_INFO.json` | 机器可读冻结信息（UTC 时间、源路径与 SHA、行数预算、页数、gate22/wide22 摘要） |
| `SHA256SUMS.txt` | 本目录除自身外全部文件的 SHA-256（`sha256sum -c` 通过） |

两套标准**不是同一线格式**：QP 使用 **12 B** 容器，魔数 `QP`（`0x51 0x50`）；QNC4 使用
**14 B** 容器，魔数 `QNC4`。二者独立解码、互不兼容，也不存在统一运行时分发 API。

## 2. 主标准：QP v1（4:4:4 统一 Trait 核）

- 文件：`core/qoi_unified.h`（503 counted）、`core/qoi_unified_core.h`（247 counted）、
  `core/QP-spec.md`、`core/QP-spec.pdf`（2 页 A4）、`core/qp_decode.py`、`core/README.md`。
- 预算：**750 counted / 357 分号 / 32,552 B**（物理 781 行）；满足 ≤800 counted / ≤800 分号 /
  ≤44 KiB 主标准门禁，`tools18` 审计 **7/7 PASS**，0 压行。
- 覆盖：紧排 `RGB24`/`RGBA32`、平面 `I444`/`YUVA444P`，以及 `qpu_view` 参数化布局
  （30 种 RGB/RGBA 通道排列，NV24/AYUV 等 4:4:4 视图互换）；同一逻辑像素序列的码流与布局无关。
- 容器：12 B = `QP` + channels(3/4) + model(0=RGB, 1=YUV 4:4:4) + LE32 W + LE32 H；
  `model` 只能为 0/1，高位标志（含 `strip64`）一律拒绝；无 CRC/长度字段/终止标记。
- API：`qpu_encode`、`qpu_decode`、`qpu_encode_planar444`、`qpu_decode_planar444`、
  `qpu_encode_view`、`qpu_decode_view`；单编译单元定义 `QOI_UNIFIED_IMPLEMENTATION` 后包含
  `qoi_unified.h`。最小用法见 `core/README.md`。

## 3. 可选扩展：QNC4 v1（4:2:0 / 4:2:2 共享采样 Trait 块核）

- 文件：`ext_yuv/qoi_yuv.h`、`ext_yuv/QNC4-spec.md`、`ext_yuv/QNC4-spec.pdf`（2 页 A4）、
  `ext_yuv/qnc4_decode.py`、`ext_yuv/README.md`。
- 预算：**1382 counted / 1425 物理行 / 916 分号 / 58,033 B**，0 压行；按任务书独立扩展预算
  （目标 ≤1350、止损 ≤1400）执行，**超 800/800/44 KiB 主标准门禁**，`tools18` 3/7 预算项
  FAIL 如实保留。
- Profiles：I420 `0x01`、YUVA420P `0x15`、I422 `0x41`、YUVA422P `0x55`；4:2:0 与 4:2:2
  通过编译期采样 trait（`sy=2`/`sy=1`）共享同一 16 样本 SWAR 块核。
- 容器：14 B = `QNC4` + format flag + `hflags=0` + LE32 W + LE32 H；旧 `QNC3` 魔数现报
  `MAGIC` 错误。**QNC3 旧草稿（spec16 与历史 qnc3-spec21）已被 QNC4 取代**，仅归档保留。
- API：`qoi_next_encode`、`qoi_next_decode`、`qoi_next_parse_header`（单头内已含 exp19 的
  容器/API），底层为 `qy_yuv_encode`/`qy_yuv_decode`；单编译单元定义
  `QOI_NEXT_IMPLEMENTATION` 后包含 `qoi_yuv.h`。最小用法见 `ext_yuv/README.md`。

## 4. 边界与已知取舍

- **线格式互斥**：QP 12 B `"QP"` vs QNC4 14 B `"QNC4"`；核心不含 4:2:0/4:2:2，扩展不含
  RGB/RGBA、I444/YUVA444P。
- **4:4:4 能力与并行**：逐像素状态机，无块内数据级 SIMD（仅布局转置层可向量化）。
  `strip64` 未定义（延后为未来 `QP model` bit / `QNC4 hflags` 位）；当前并行由调用方按
  独立帧或 64 行条带切片提供。
- **4:2:0/4:2:2**：共享采样 trait；4:2:2 由 RGB 确定性派生输入验证，**非原生采集格式、
  无 QOY 4:2:2 基线**，422 计时仅为 102 项子集参考；扩展已内建行首 LEFT=0 的 rowzero，
  块级 AVX2/NEON 60,612 块逐字节等价（详见 `simd17/CUDA_COMPAT.md`）。
- **无上游 YUV 4:4:4 基线**：I444/YUVA444P 仅作参考记录，不构成对 QOY3/QOY4 的竞争声明。
- **视图路径**：通用 `qpu_view` 编码按像素除法（非热路径）；平面/视图解码无容量参数，
  调用方保证缓冲与 stride/step/offset 合法。
- **扩展预算**：1382 ≤ 1400 止损，但未达 1350 目标（超 32 行），且超主标准三项门禁。

## 5. 性能 / gate 状态（如实引用，不改结论）

- **gate22 正式判定：FAIL_POINT（FAIL）**。36 个 gated 判定单元：PASS 22 / FAIL_POINT 6 /
  FAIL_CI 8 / UNMEASURED 0。8 套件中仅 `rgb_strat`、`rgb_full59` 与 422 子集通过；RGBA
  与 I420/YUVA 存在未过自设 stretch 阈值或相对 exp19 的 CI/点估计失败（如 `rgba_full148`
  vs QOI 编 1.446<1.70、解 1.263<1.45；`i420_full320` vs exp19 解 0.957<0.98；
  `yuva_strat` vs exp19 解 0.964<0.98）。**14 个失败单元不得表述为通过**。
- **相对上游 8 个方向均 >1.0**：QP 对 QOI（RGB/RGBA 编/解）与 QNC4 对 QOY3/QOY4
  （I420/YUVA 编/解）的点估计在 strat/full 两套件中全部大于 1.0（最低为 `i420_full320`
  编码 1.066× QOY3），但部分低于预注册通过线，故 gate 仍为 FAIL。
- **wide22 全量正确性（0 失败）**：1,139 项 × 2 codec = 2,278 次回环全部通过，133 项
  NV12/NV12A 转换可逆；候选合计 2,016,990,320 B vs 上游 2,350,355,613 B（−14.184%），
  1,111 胜 / 0 平 / 28 负（负项均为小图标压缩率差异，非正确性失败）；原生 1,006 项 =
  QP 449 + QNC4 557；派生 422 898 项回环 0 失败（4.1039 bpp，非原生、无 QOY 基线）；
  444 单调 449 项 `bad=0`，I420 < I422 < I444 且 YUVA420P < YUVA422P < YUVA444P。
- 详细证据：[gate22/REPORT.md](../gate22/REPORT.md)、[wide22/REPORT.md](../wide22/REPORT.md)、
  [round22-verify/REPORT.md](../round22-verify/REPORT.md)（独立复核）以及
  [qoi-next-validation-22.md](../../../docs/qoi-next-validation-22.md)（封板总报告）。

## 6. 快速校验

```bash
cd research/qoi-next/release22
sha256sum -c SHA256SUMS.txt        # 本包全部文件：OK
sha256sum core/* ext_yuv/*         # 与源目录逐字节一致（对照 REPORT.md）
# 源目录保留的交叉脚本（不随包复制）：
python3 -B ../qp-spec21/crosscheck_qp.py
python3 -B ../qnc4-spec22/crosscheck_qnc4.py
```

相关总览与历史见 [research/qoi-next/README.md](../README.md) 与
[qoi-next-validation-22.md](../../../docs/qoi-next-validation-22.md)。
