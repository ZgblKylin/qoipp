# QP v1 核心规范（qp-spec21）交付报告

- 任务：共享任务板 `task-114`（已 claim）；Timeline `tree-7b2472075ffc99a8`（QOI Next 第21轮）；agent `spec21`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/qp-spec21/`、`research/qoi-next/qnc3-spec21/` 与 ignored `bin/qoi-next-research/build-spec21/`；未修改其他目录；**未执行 git add/commit/stage**；未启动正式静默窗口（无计时声明）。
- 规范对象：`c99ref21_core/qoi_unified.h` + `qoi_unified_core.h`（SHA-256 `b4933bdc24a73e71baed0b68a8f722fe75281a287ea9e5399c4c5b74844bcd3f` / `a46cbe006f32d72173c02282c1fa67a15aef0ee64c5eaa4a3d73a0eb385d231c`）。

## 1 交付物与 SHA-256

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `QP-spec.md` | 规范正文（D/E 标注） | `a1e525cc7be4652f5d3af6e8acb05ec6d2becd0f85ef3c40f9438441d2e2bef5` |
| `QP-spec.print.html` | 打印 HTML（由 md 生成） | `762c00375e920e33faa9613aa064bf4b5379af5018c813ba0c07abf6912877a8` |
| `QP-spec.pdf` | 2 页 A4 PDF（Windows Chrome 生成） | `3dbae3a97ae7092a049eed48310ba7de48fcb27180cb7e929bd179a65c1755bf` |
| `BUILD_INFO.json` | md/html/pdf/源头 SHA、页数、字数统计 | `87965bc421b02b52b2d28c0ba5bbe5bc2693f4403171ffa19eddc5dfa0005904` |
| `validation.json` | 三路页数/A4/哈希/公式/代码跨度/锚点/交叉验证 | `5116ed8c1d244e7dfdaeb26a63d518c85e4873e5144bded8e767267855fdd3b8` |
| `qp_decode.py` | 按本规范独立实现的 Python 解码器（未复用 C 逻辑） | `da7fa196331e3e0dedb50400c56373f6fb7c59eb6f58a2e75ccb5e41545cf558` |
| `crosscheck_qp.py` | 对 `c99ref21_core` 的编码/解码/视图/手工向量/fuzz 交叉脚本 | `14248316255d0afe29fc756db9cc90a7c1dd49e1ae7cac7ec07672d7a632ed49` |
| `crosscheck_results.json` | 交叉与 fuzz 结果（`errors=[]`, `ok=true`） | `f169f07f080eb9834097a37ad147b848ce0b91cd8bea9b4fc3808df1e446de66` |
| `build_print.py` / `validate_pdf.py` | 由 `qnc3-spec16` 工具改造（Windows Chrome + pypdf/PyMuPDF） | `2b471e1f874dc3a70afd281f8ec83738fe2b1a9bb23f45d800f7f53982f9c616` / `69a20fdbe6d6e3a2b09f6cac476e6c3284a2eae6a9180e5fcdce23aa5ca9bcf9` |
| `SHA256SUMS.txt` | 本目录交付文件清单（不含自身） | 由脚本生成 |

## 2 PDF 校验（严格 2 页 A4）

`py -3 research/qoi-next/qp-spec21/validate_pdf.py`（`PYTHONPATH=bin/qoi-next-research/build-spec16/winpkgs`）→ `validation.json` **passed=true**：

- 页数：pypdf **2**、PyMuPDF **2**、原始 `/Type /Pages /Count` **2**；每页 A4 594.96×841.92 pt（±0.2）。pypdf 页字符数 4226 / 3606；MuPDF 4171 / 3541。
- 哈希闭环：`BUILD_INFO.md_sha256/html_sha256/pdf_sha256` 与当前文件一致；`source_header_sha256` 与 `qoi_unified.h` 一致且出现在正文；`validation.json` 记录 md/html/pdf SHA 与 BUILD_INFO 全部字段。
- 内容检查：全部 **161 个 markdown 代码跨度**（去除空白后）在 PDF 抽取文本中逐字出现；FORMULAS 关键字段/公式全部在 pypdf 与 MuPDF 文本中出现；8 个锚点十六进制向量在 md 与 PDF 中出现，且对应手工用例在 `crosscheck_results.json.handcraft_valid` 中经 C+Python 双解码验证；`final_sentence_present=true`。
- 排版：正文 8.6pt、表格 7.4pt（满足核心规范字号 ≥7.0pt）、A4 页边距 5/6 mm；Windows Chrome headless `--no-pdf-header-footer` 生成；150 dpi 渲染图在 ignored `build-spec21/render/qp-spec21-page-{1,2}.png`。

## 3 规范覆盖

- §1：`QP` 12 B 容器（`QP`、channels 3/4、model 0=RGB / 1=YUV444、LE32 W/H）、维度上限 `W·H≤400000000`、**恰好消费全部载荷**（尾随字节拒绝）、截断/保留 `0xFD`/3 通道 Alpha 算子/容量边界、编码容量 `12+W·H·(ch+1)`。
- §2：逻辑像素 `uint32_t` 与字节序（R,G,B,A / Y,U,V,A，3 通道 Alpha 恒 255）、Trait 表（颜色变换、INIT 0xFF000000 / 0xFF808000、通道数、位宽、哈希 `((v^(v>>16))·0x45D9F3B)>>26`、AVG 预测）、首行 `P=prev` 与其余行 `AVG(prev,up)`、cache 初始 `cache[h(INIT)]=INIT` 与更新规则（INDEX/RUN/UP_RUN 不更新）。
- §3：10 类算子（INDEX64、DIFF、LUMA、WIDE_LUMA、RUN、UP_RUN、LUMA_A、OP_A、RGB、RGBA）的字节布局与解码公式；RUN 跨行、UP_RUN 行内限制与 prev 语义；`0xFD` 保留拒绝；3 通道 Alpha 算子拒绝。
- §4：紧排 RGB24/RGBA32（末像素只写 3 B）、平面 I444/YUVA444P（全分辨率、无填充）、`qpu_view` 地址公式 `plane[k]+y·stride[k]+x·step[k]+offset[k]` 与约束、编码/解码入口与容量/返回语义、布局无关码流与回环一致性。
- §5：参考编码选择（E）与逐项负向/边界清单；§6：8 行锚点向量（C99+Python 双解码对账）。

## 4 独立 Python 解码器与交叉验证

`qp_decode.py` 仅依据 `QP-spec.md` 编写（未移植 C 代码；自行实现哈希、AVG、字段解码、RUN/UP_RUN 行界与缓存规则），入口 `parse_header(data)` / `decode(data, stats=None)`；失败抛 `DecodeError`（TRUNCATED/MAGIC/HEADER/GRAMMAR/TRAILING）；输出按模型的 native 紧排（model 0 打包 RGB/RGBA；model 1 平面 Y|U|V[|A]）。

`crosscheck_qp.py` 使用 C harness（`bin/qoi-next-research/build-spec21/qp_harness.c`，直接 include `qoi_unified.h` 并调用公开入口 `qpu_encode / qpu_encode_planar444 / qpu_encode_view / qpu_decode / qpu_decode_planar444 / qpu_decode_view`）与 Python 解码器对拍，结果（`crosscheck_results.json`）：

| 项 | 数量 | 结果 |
|---|---:|---|
| 编码用例（4 模型 × 12 尺寸 × 8 图案） | 384（RGB24/RGBA32/I444/YUVA444P 各 96） | C 回环 384/384，Python 输出 384/384 与输入逐字节一致，头字段一致 |
| 视图编码（5 布局 × 77 用例） | 385 | 视图流与紧排/平面流 **385/385 逐字节相同**；Python 解码 385/385 一致 |
| 视图解码（5 布局 × 77 用例） | 385 | 输出 385/385 与原始逻辑像素一致；未使用填充字节哨兵保持 **385/385**；解码返回 W·H·ch |
| 手工向量 | 46（19 有效 + 27 负向） | 接受/拒绝与 C 完全一致；有效输出 19/19 与期望逐字节一致 |
| Fuzz（变异/截断/随机） | 10,500 | 跳过 197（头合法但输出 >64 MiB 的超大维度，两侧一致跳过）；接受 738、拒绝 9,565；C `decfuzz`/`vfuzz layout0`/`vfuzz layout1` 与 Python 的接受/拒绝、长度、FNV-1a64 哈希全部一致；**errors=[]** |

- 编码流算子覆盖（Python stats）：INDEX 1373、DIFF 688、LUMA 5721、WIDE_LUMA 893、RUN 583、UP_RUN 137、LUMA_A 3100、OP_A 16、RGB 9350、RGBA 7189（10 类全覆盖）。
- 视图布局：0 打包；1 平面+3 B 填充；2 反序打包（通道字节逆序）；3 反序平面；4 半平面（Y 平面 + UV 交织 + A 平面）；覆盖 4 模型与 3/4 通道。
- 手工负向覆盖：短流/坏 magic/channels/model 2、model 3（strip64 高位）、W/H 为 0、乘积越界、空载荷、各算子截断、尾随字节、`0xFD`、3 通道 `FA/FC/FF`、首行 UP_RUN、UP_RUN 跨行（短/长）、RUN 越界（短/长）。
- Fuzz 生成：以编码流为种子做截断/追加/删段/位翻转/改字节/插入/复制片段/保头随机载荷，加 500 条带小维度合法头（或随机 format）的随机流；超大输出用例由两侧同一规则跳过（不参与比较）。

## 5 规范与实现的核对说明（发现的问题）

- **未发现 C99 参考实现与本文 D 规则不一致之处**：所有编码、解码、视图、手工向量与 10,500 fuzz 对拍 `errors=[]`。
- 校验过程中发现并修正的是**本报告作者自己的 Python 解码器**的一处问题（420 Alpha 槽 LEFT 基值读取时机；见 QNC3 报告），非 C 实现问题；QP 解码器未发现偏差。
- 规范中明确的实现边界：`strip64` **未实现**（model 字节只接受 0/1，≥2 拒绝；无高位标志）；无结束标记/CRC；`qpu_decode` 只接受 model 0、`qpu_decode_planar444` 只接受 model 1 且尺寸/Alpha 匹配；`qpu_decode_view` 还要求头 model/channels 与 view 一致；4:2:0/4:2:2 不在 QP 核。
- `qpu_view_ok` 仅校验 channels∈{3,4}、model≤1、plane[k] 非空、step[k]≠0；stride/offset 不校验（调用方保证）。
- 解码不校验编码器范围/最小性：DIFF 的 2-bit、LUMA 的 4-bit、WIDE 的 6-bit 字段取任意值均按公式解码；INDEX 槽号与哈希不一致也接受（spec §3/§5 已写明）。
- 4:4:4 无 SIMD/多线程实现要求；相关性能证据见 `c99ref21_core/REPORT.md`，本规范不作性能声明。

## 6 复现

```sh
# 1) C harness（WSL gcc）
gcc -std=c99 -O2 -Iresearch/qoi-next/c99ref21_core \
  bin/qoi-next-research/build-spec21/qp_harness.c -o bin/qoi-next-research/build-spec21/qp_harness
# 2) 交叉 + fuzz（WSL python3）
python3 -B research/qoi-next/qp-spec21/crosscheck_qp.py
# 3) Windows 生成 PDF 并校验
py -3 research/qoi-next/qp-spec21/build_print.py --pdf
$env:PYTHONPATH='bin/qoi-next-research/build-spec16/winpkgs'; py -3 research/qoi-next/qp-spec21/validate_pdf.py
```

## 7 限制

- 规范是「语法 + D 语义」；参考编码器选择（E）只作兼容性说明，不测试所有编码决策。
- Fuzz 以合法编码流变异为主：接受率约 7%（738/10500），随机流多为拒绝；未对任意畸形流的回溯性能作时间上界承诺。
- 交叉验证的 C 侧为 `c99ref21_core` 编译出的验证 harness（含公开 API）；未对照上游 QOI 或 exp19 的码流（该部分证据见 `c99ref21_core/REPORT.md`：RGB/RGBA 与 exp19 逐字节 diffs=0）。
- 无 strip64/rowzero/多线程/SIMD 规范内容（实现未提供）；4:4:4 以外的采样不在本文。