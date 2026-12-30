# release22 打包报告（E+ 冻结发布包）

- 执行者：agent `release22`；共享任务板 `task-120`；Timeline `tree-f98d717a2e44818d`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/release22/`；未修改任何实现/规范/数据/上游目录；未执行 `git add/commit/stage`。
- 冻结时间（UTC）：`2026-12-30T10:53:28Z`（Asia/Shanghai 18:53:28）。
- 性质：只复制/整理第21–22轮已冻结产物，不改实现；**本包不构成 gate 通过声明**。

## 1. 打包范围

E+ 分层双标准：

- `core/`（主标准 QP v1，4:4:4 统一 Trait 核）：`qoi_unified.h`、`qoi_unified_core.h`、
  `QP-spec.md`、`QP-spec.pdf`、`qp_decode.py`，另附 `README.md`（33 行最小用法/来源说明，不计核心预算）。
- `ext_yuv/`（可选扩展 QNC4 v1，4:2:0/4:2:2 共享采样 Trait 块核）：`qoi_yuv.h`、
  `QNC4-spec.md`、`QNC4-spec.pdf`、`qnc4_decode.py`，另附 `README.md`（35 行，不计核心预算）。
- 顶层：`README.md`（100 行，E+ 结构/边界取舍/调用入口/状态）、`RELEASE_INFO.json`（机器可读冻结记录）、
  `REPORT.md`（本文件）、`SHA256SUMS.txt`（除自身外全部文件清单）。

复制来源：`c99ref21_core/`、`qp-spec21/`、`c99ref21_yuv/`、`qnc4-spec22/`。全部 9 个冻结产物
逐字节复制；独立 Python 解码器仅依据各自规范编写（来源报告声明），交叉脚本留在源目录，未随包复制。

## 2. 冻结产物 SHA-256 与源一致性

| release22 内路径 | SHA-256 | 与源目录一致 |
|---|---|---|
| `core/qoi_unified.h` | `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` | 是 |
| `core/qoi_unified_core.h` | `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c` | 是 |
| `core/QP-spec.md` | `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5` | 是 |
| `core/QP-spec.pdf` | `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` | 是 |
| `core/qp_decode.py` | `da7fa196331e3e0dedb50400c56373f6fb7c59eb6f58a2e75ccb5e41545cf558` | 是 |
| `ext_yuv/qoi_yuv.h` | `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3` | 是 |
| `ext_yuv/QNC4-spec.md` | `25ef48005032ec6b09216ded90363d4a7e0aa8196987fc6b9d71a7dca5a735f5` | 是 |
| `ext_yuv/QNC4-spec.pdf` | `0eb18d0891b85d31b47962eb2c31bab8cbe2148f97ac1f60ab2bf79c026c2dfd` | 是 |
| `ext_yuv/qnc4_decode.py` | `00e66d10fb191ddf8ca1be451866d36fbae3f5630b5ee576c48070c859c8b209` | 是 |

与任务书给出的冻结 SHA 一致：`qoi_unified.h` `b4933bdc…`、`qoi_unified_core.h` `a46cbe00…`、
`qoi_yuv.h` `553f4bb6…`；MD/PDF/decoder 的 SHA 亦与 `qp-spec21/SHA256SUMS.txt`、
`qnc4-spec22/SHA256SUMS.txt`、各自 `validation.json`/`BUILD_INFO.json` 记录一致。

## 3. 行数预算复核（打包时运行 `tools18/count_lines18.py`）

| 文件 | counted | 物理行 | 分号 | bytes | tools18 |
|---|---:|---:|---:|---:|---|
| `qoi_unified.h` | 503 | 525 | 205 | 22,677 | 7/7 PASS |
| `qoi_unified_core.h` | 247 | 256 | 152 | 9,875 | 7/7 PASS |
| **core 合计** | **750** | **781** | **357** | **32,552** | 满足 ≤800 / ≤800 / 44 KiB，0 压行 |
| `qoi_yuv.h` | 1382 | 1425 | 916 | 58,033 | 4/7 PASS；3/7 FAIL 均为预算项 |

- 主标准 QP：750 counted（目标 ≤750、硬限 ≤800）、357 分号、32,552 B（≤45,056 B）、
  >120 行 0、>140 行 0、逗号串行 0、≥3 分号行 0；与 `c99ref21_core/REPORT.md` 一致。
- 扩展 QNC4：1382 counted（目标 ≤1350 未达、超 32 行；止损 ≤1400 未触发）、916 分号、
  58,033 B；>120 行 1（第 913 行，121 字符）、>140 行 0、逗号串行 0、压行 0。
  **明确超出 800/800/44 KiB 主标准三项门禁**，按独立扩展预算记录；与 `c99ref21_yuv/REPORT.md` 一致。
- 打包阶段仅复核复制后的头文件与源文件 SHA 相同，未重新编译/跑单测/计时/模糊测试。

## 4. 规范与 PDF

- `QP-spec.pdf`：460,831 B，**2 页 A4**；源 `qp-spec21/validation.json` 记录 `pages=2`、
  `pypdf_pages=2`、`mupdf_pages=2`、`pdf_pages_raw_count=2`、`pages_exactly_two=true`、`a4_pages=true`。
- `QNC4-spec.pdf`：561,628 B，**2 页 A4**；源 `qnc4-spec22/validation.json` 同样记录三路页数=2 且 A4。
- 两个 PDF 的 SHA 与各自 `BUILD_INFO.json` 的 `pdf_sha256`、`SHA256SUMS.txt` 及复制件一致；
  `QP-spec.md`/`QNC4-spec.md` 的 SHA 亦与 `BUILD_INFO.json.md_sha256` 一致。

## 5. SHA256SUMS 校验

- `SHA256SUMS.txt` 覆盖本目录除自身外的**全部 14 个文件**：顶层 `README.md`、`RELEASE_INFO.json`、
  `REPORT.md` 共 3 个；`core/` 6 个（2 头 + 2 规范 + 1 解码器 + README）；`ext_yuv/` 5 个
  （1 头 + 2 规范 + 1 解码器 + README）；`SHA256SUMS.txt` 自身不列入。
- 校验命令：`cd research/qoi-next/release22 && sha256sum -c SHA256SUMS.txt` → **全部 OK**（14/14）。
- 另以 `Get-FileHash` 与源目录逐文件比对，9 个冻结产物 **9/9 匹配**。

## 6. gate22 / wide22 结论（原样引用，不修改）

- **gate22 正式判定：`FAIL_POINT`（FAIL，未通过）**：36 个 gated 判定单元 = PASS 22 / FAIL_POINT 6 /
  FAIL_CI 8 / UNMEASURED 0；预注册阈值、成员、seed、bootstrap 未修改。8 套件中
  `rgb_strat`/`rgb_full59`/`422_subset` 通过，`rgba_strat`/`rgba_full148`/`i420_strat`/
  `i420_full320`/`yuva_strat`/`yuva_full119` 未通过；`444_reference` 仅记录。详见
  `research/qoi-next/gate22/REPORT.md`（本包不复制）。
- **相对上游 8 个方向点估计均 >1.0**（QP 对 QOI 的 RGB/RGBA 编/解，QNC4 对 QOY3/QOY4 的
  I420/YUVA 编/解，strat/full 两套件；最低 `i420_full320` 编码 1.0664× QOY3），但多方向未达
  预注册通过线或相对 exp19 的 ≥0.98 CI/点估计要求（如 `i420_full320` 解码 vs exp19 0.9574，
  `yuva_strat` 解码 vs exp19 0.9644，`rgba_full148` vs QOI 编码 1.4458/解码 1.2634），故总体仍为 FAIL。
- **wide22**：1,139 项 × 2 codec = 2,278 次回环 0 失败，133 项 NV12/NV12A 转换可逆且回转一致；
  候选 2,016,990,320 B vs 上游 2,350,355,613 B（−333,365,293 B，−14.184%），1,111 胜/0 平/28 负
  （28 负均为小图标压缩率差异，非正确性失败）；原生 1,006 = QP 449 + QNC4 557；派生 4:2:2 898 项
  回环 0 失败（4.1039 bpp，非原生、无 QOY 4:2:2 基线）；444 单调 449 项 `bad=0`，I420 522,141,951 <
  I422 627,084,216 < I444 958,362,300 B，YUVA420P 526,627,097 < YUVA422P 631,860,561 <
  YUVA444P 965,086,381 B；固定集交叉核对 14/14 一致。详见 `research/qoi-next/wide22/REPORT.md`。
- 独立复核与总报告在打包快照时（2026-12-30T10:53:28Z）尚未落盘：
  `research/qoi-next/round22-verify/REPORT.md`、`docs/qoi-next-validation-22.md` 由对应 agent 另行交付，
  本包只引用不复制；其结论以实际落盘为准。

## 7. 未包含项

- `c99ref21_core/` 与 `c99ref21_yuv/` 的 tests、build 脚本、bench、插件、REPORT.md、results 等；
- `qp-spec21/`、`qnc4-spec22/` 的交叉/构建/校验脚本与结果、`BUILD_INFO.json`、`validation.json`、
  `REPORT.md`、print HTML、`qnc4_harness.c` 等（保留在源目录，需交叉验证时在原目录运行）；
- `gate22/`、`wide22/` 的预注册、脚本、原始 CSV/JSON 与报告；
- `round22-verify/` 与 `docs/qoi-next-validation-22.md`（其他 agent 产出）；
- 旧 `QNC3` 草稿（`qnc3-spec16`、`qnc3-spec21`）及被取代实现（`c99ref16`、`exp19_*` 等）；
- 上游基线 `third_party/qoi.h`、`third_party/qoy.h`；`bin/` 构建产物与派生语料。

## 8. 复现校验

```bash
cd research/qoi-next/release22
sha256sum -c SHA256SUMS.txt
# 可选：在源目录重跑行数审计（WSL）
python3 -B ../tools18/count_lines18.py core/qoi_unified.h core/qoi_unified_core.h ext_yuv/qoi_yuv.h
```
