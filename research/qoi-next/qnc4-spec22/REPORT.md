# QNC4 v1 扩展规范（qnc4-spec22）交付报告

- 任务：共享任务板 `task-117`；Timeline round22（QOI Next 第22轮）；agent `qnc4`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。
- 写入范围：仅 `research/qoi-next/c99ref21_yuv/`（必要的魔数/断言/报告修改）、`research/qoi-next/qnc4-spec22/`（新增）与 ignored `bin/qoi-next-research/build-qnc4/`；未修改其他历史目录；**未执行 git add/commit/stage**。
- 规范对象：`c99ref21_yuv/qoi_yuv.h`（SHA-256 `553f4bb6d868e0b4013e16e4effb256e24ff257289cf1784df06066c5cf250b3`）；四个 profile：I420 `0x01`、YUVA420P `0x15`、I422 `0x41`、YUVA422P `0x55`。
- 版本关系：**本规范（QNC4）取代此前两个同名魔数草稿**：已作废的 `QNC3-spec16`（`c99ref16/qoi_next.h`，tag15=ESCAPE3，与扩展核线格式不同）与历史草稿 `QNC3-spec21`（本规范的前一版，仅魔数为 `QNC3`）。`QP` 主核心规范不变。

## 1 版本化变更（QNC3 → QNC4）

- 仅有 4 字节魔数变化：`QNC4`（hex `51 4e 43 34`）替代 `QNC3`（`51 4e 43 33`）；flags、hflags、14 B 头布局、语法、载荷、API enum/错误码/语义与 `c99ref21_yuv/qoi_yuv.h` 的其余全部行为**不变**。
- 目的：消除与作废 `spec16`（tag15=ESCAPE3 等）的同名冲突；旧 `c99ref16` 解码器在首 4 字节即报 `ERR_MAGIC`，不会再误把 `HALF_FIXED(tag15)` 当作 `ESCAPE3` 或错位行首 `LEFT`。
- 锚点向量：8 个锚点的流 hex 仅首 4 字节由 `514e4333` 变为 `514e4334`，其余字节与解码 raw 完全不变。
- 旧 `QNC3` 流（`exp19_yuv` 以及第21轮 `c99ref21_yuv` 输出）：`stream[4:]` 与 QNC4 流逐字节相同；如需解码，可仅把首 4 字节重标为 `QNC4`，或使用历史草稿 `qnc3-spec21/qnc3_decode.py`。

## 2 交付物与 SHA-256

| 文件 | 说明 | SHA-256 |
|---|---|---|
| `QNC4-spec.md` | 扩展规范正文（QNC4，D/E 标注） | `25ef48005032ec6b09216ded90363d4a7e0aa8196987fc6b9d71a7dca5a735f5` |
| `QNC4-spec.print.html` | 打印 HTML | `c7a9f63994550df7ecde881a3067da9fc27bb690fcbd506ff54743aaa0d617af` |
| `QNC4-spec.pdf` | 2 页 A4 PDF（Windows Chrome 生成） | `0eb18d0891b85d31b47962eb2c31bab8cbe2148f97ac1f60ab2bf79c026c2dfd` |
| `BUILD_INFO.json` | md/html/pdf/源头 SHA、页数、字数统计 | `46a9a97a37708c5be1588be663ca153d5e630d088744c558819a75e4ea65f38d` |
| `validation.json` | 三路页数/A4/哈希/公式/代码跨度/锚点/交叉验证 | `936b0169d2b45607a2a406e39fea96ef2a7e82ec116a871bd9400218bcc00674` |
| `qnc4_decode.py` | 按本规范独立实现的 Python 解码器（未复用 C 逻辑） | `00e66d10fb191ddf8ca1be451866d36fbae3f5630b5ee576c48070c859c8b209` |
| `crosscheck_qnc4.py` | 对 `c99ref21_yuv` 的编码/解码/手工向量/fuzz 交叉脚本（自动严格编译 harness） | `d551500ce1b2bba71cf35327cd5189b3218adc611c6b38aaf4a096c0f5d987b6` |
| `crosscheck_results.json` | 交叉与 fuzz 结果（`errors=[]`, `ok=true`） | `0b06dc69aee21dcc0128f0432a517c5ee556c09a5e87226121b54622de6653c7` |
| `qnc4_harness.c` | C99 交叉验证 harness 源码（`qoi_next_encode/decode` 封装，供脚本编译） | `f3b8c7a8c393a040488a0863e82021701735649574276f9c77ad8dc9d8654c23` |
| `build_print.py` / `validate_pdf.py` | 由 `qnc3-spec21` 工具改造（Windows Chrome + pypdf/PyMuPDF） | `fdbe102a22907871481cd23567477e6c1425b586b565775a30953c29f1b78f5f` / `3cde5e7de732ffd27bee7af92247f6fa009b7288ae3811357f339ab556e1b545` |
| `SHA256SUMS.txt` | 本目录交付文件清单（不含自身） | 由脚本生成 |

## 3 PDF 校验（严格 2 页 A4）

`py -3 research/qoi-next/qnc4-spec22/build_print.py --pdf` 后 `$env:PYTHONPATH='bin/qoi-next-research/build-spec16/winpkgs'; py -3 research/qoi-next/qnc4-spec22/validate_pdf.py` → **passed=true**：

- 页数：pypdf **2**、PyMuPDF **2**、原始 `/Type /Pages /Count` **2**；每页 A4 594.96×841.92 pt（±0.2）。pypdf 页字符数 6366 / 5967；MuPDF 6331 / 5968。
- 哈希闭环：`BUILD_INFO.md_sha256/html_sha256/pdf_sha256` 与当前文件一致；`source_header_sha256` 与 `qoi_yuv.h` 一致且出现在正文；`validation.json` 记录 md/html/pdf SHA 与 BUILD_INFO 全部字段。
- 内容检查：全部 **196 个 markdown 代码跨度**在 PDF 抽取文本中逐字出现；FORMULAS 关键字段/公式全部在 pypdf 与 MuPDF 文本中出现；8 个锚点十六进制串（`514e4334...`）在 md 与 PDF 中出现，9 个锚点手工用例在 `crosscheck_results.json.handcraft_valid` 中经 C+Python 双解码验证；`final_sentence_present=true`。
- 排版：正文 7.6pt、表格 6.9pt（满足扩展规范字号 ≥6.8pt），A4 页边距 4.5/5.5 mm；Windows Chrome headless 生成；150 dpi 渲染图在 ignored `build-qnc4/render/qnc4-spec22-page-{1,2}.png`。两页内容衔接正常（第1页末为 §4 开头，第2页自 kind 1 条目接续，末为 §7 锚点与说明）。

## 4 规范覆盖

- §1：`QNC4` 14 B 头（`QNC4`、format flag、hflags=0、LE32 W/H）、四 profile、raw 布局与字节数、API enum/错误码与**先报先得校验顺序**、`qoi_next_encode/decode/parse_header` 语义、`out_format`/清零/失败语义、**恰好消费载荷**（TRAILING vs GRAMMAR）、`QOI_NEXT_ROW_RUN` 描述符标志行为、colorspace 忽略；明确 `QNC3` 魔数现报 MAGIC。
- §2：共享 n 样本残差块：ZERO、FIXED w=1..8（偏移二进制）、SPARSE1、SPARSE-SMALL、SPARSE8、SPARSE2、ESCAPE2/4、**HALF_FIXED(tag15)** 的载荷、n=16 与尾块 n<16 的路径差异、位图严格性与未用位宽松性；明确 tag15 不是 ESCAPE3。
- §3：420（32×2，4Y+1U+1V）与 422（32×1，2Y+1U+1V）几何、`cw`、`n0/n1/nc`、rows/y0、4 B/3 B 组头字段位置、422 bits22..23 严格为 0、满组块数 6/10 与 4/8、普通组块顺序与 LEFT/UP 基值表。
- §4：kind 0/1/2/3；跨行零游程（count 5 bit + 扩展、LEFT 行首传播、UP 跨行）；短组（yup/achg、保留位 bits2,5..7、无 yconst）；**420 四码 A 子头**（am0 1 B、am1 2 B、am2 3 B 四字段且 bits22..23 为 0、am3 mask≠0/k≤2 且 k=1 时 bits11..15 为 0）；**422 三码 A 子头**（am0 1 B、am1 2 B、am2 2 B 两块且 bits12..15 为 0 且 n1=0 时右字段为 0、am3 1 B 单槽且 slot=1 需 n1>0）；未选槽按 field=0（tag0/LEFT）填充；行首值只依赖 gx。
- §5：严格失败/必须接受（宽松点）汇总；§6：参考编码选择（E）；§7：8 行锚点向量（C99+Python 双解码对账）。

## 5 独立 Python 解码器与交叉验证

`qnc4_decode.py` 仅依据 `QNC4-spec.md` 编写（未移植 C 逻辑；自实现位打包、偏移二进制/有符号 nibble、位图、ESCAPE/HALF_FIXED、420/422 几何、A 子头与错误顺序），入口 `parse_header(data)` / `decode(data, stats=None)` / `raw_size(fmt,W,H)`；失败抛 `DecodeError`（MAGIC/TRUNCATED/FLAGS/DIMENSIONS/LIMIT/GRAMMAR/TRAILING）；输出 Y|U|V[|A] 平面串接。魔数检查为 `QNC4`，旧 `QNC3` 头报 MAGIC。

`crosscheck_qnc4.py` 在 WSL 运行时用 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror` 编译 `qnc4_harness.c` 到 ignored `build-qnc4/qnc4_harness`（stdout/stderr 均为空，`harness.warning_free=true`；日志 `build-qnc4/qnc4_harness_build.log`），结果（`crosscheck_results.json`）与上一版逐项一致：

| 项 | 数量 | 结果 |
|---|---:|---|
| 编码用例（4 格式 × 14 尺寸 × 9 图案） | 504（I420/YUVA420P/I422/YUVA422P 各 126） | C 回环 504/504，Python 输出 504/504 与输入逐字节一致，头 magic=`QNC4`/format/hflags/W/H 一致 |
| 手工向量 | 108（56 有效 + 52 负向/头错误） | C/Python 接受/拒绝一致；有效输出 56/56 哈希一致；负向错误码逐项一致（含 16 个头错误码用例，含旧 `QNC3` 魔数→MAGIC、QNC4 截断→TRUNCATED） |
| Fuzz（变异/截断/随机） | 10,500 | 跳过 14（头合法但 raw >16 MiB，两侧一致跳过）；接受 765、拒绝 9,721；接受时长度/FNV-1a64 一致，拒绝时错误码一致；**errors=[]** |
| 描述符 flags 行为 | 4 + 1 | YUVA420P/YUVA422P `flags=1` 接受且流与 flags=0 **完全相同**；I420/I422 `flags=1`→FLAGS；YUVA `flags=2`→FLAGS |

- 编码/手工覆盖统计（与 QNC3 版相同，载荷未变）：tag0..15（编码流缺 tag12；手工向量 `tag16/t12`、`tag9/t12` 覆盖）；kind {0:2639, 1:547, 2:309, 3:1648}；A 子头 am {0:1, 1:395, 2:919, 3:642}；块预测 LEFT 14,621 / UP 6,495；游程方向 LEFT 360 / UP 187；手工覆盖 420/422 各 am 码、跨行游程、保留位负向、n=0 字段忽略、HALF_FIXED n=9/n=16/非法 n≤8 与 w>8、SPARSE 越界位图/位置、尾随/截断、头错误顺序等。
- 尺寸：1×1、2×1、1×2、2×2、3×3、15×2、16×2、17×3、31×2、32×2、33×5、47×5、64×16、65×7；含奇宽/奇高/尾组/多行组。图案：rand/small/flat/ramp/rowconst/upsame/sparse/hidden/alpha。
- Fuzz 生成：编码流截断/追加/删段/位翻转/改字节/插入/复制片段/保头随机载荷 + 600 条随机 format/小维度头+随机载荷；超大 raw 用例由两侧同一规则跳过。

## 6 规范与实现核对：发现的差异/兼容性风险（只报告，不改实现除魔数外）

1. **`QNC3-spec16`（旧）与 `QNC3-spec21`（历史草稿）均被本 `QNC4` 取代**：
   - `c99ref16/qoi_next.h` 的 YUV tag13/14/15 = ESCAPE2/4/**ESCAPE3**，`c99ref21_yuv/qoi_yuv.h` 的 tag13/14/15 = ESCAPE2/4/**HALF_FIXED**；本规范按后者，**无 ESCAPE3**。改魔数后旧 `spec16` 解码器在首 4 字节即报 `ERR_MAGIC`，不再可能误读。
   - 旧草稿 `QNC3-spec21` 与本 `QNC4-spec22` 的正文/解码器/锚点除魔数（以及版本取代说明）外相同；其流与 QNC4 流仅首 4 字节不同。历史草稿目录保留，不再作为有效规范。
   - `c99ref16` 的 QNC3 还含 RGB24 `0x00`/RGBA32 `0x24` 两 profile；`c99ref21_yuv` 只接受四个 YUV profile（0x01/0x15/0x41/0x55），其余 flags→FLAGS。
2. **无 strip64 / 无独立 rowzero 标志**：`qoi_yuv.h` 的 hflags 字节必须为 0；`QOI_NEXT_ROW_RUN(1)` 只在 `qoi_next_encode` 描述符层接受（仅 YUVA 合法），不写入码流、不改变载荷；所谓 rowzero 仅是 kind2 LEFT 短组在 gx=0 行首补 0（本规范按实现写明）。
3. **API 层面**：`qoi_next_decode` 的 `out_format` 只能 `KEEP` 或等于头 format；`qoi_next_parse_header` 在 `size≥4` 时先验 magic，再验长度；`qoi_next_encode` 的 `d->format` 是 enum（2..5），写入流的是 flags 表值；`d->colorspace` 忽略；`flags` 仅 0 或 YUVA+1 合法。
4. **未发现 C99 参考实现（`qoi_yuv.h`）与本文 D 规则的不一致**；本轮除 4 处魔数字面量/注释外未修改参考头文件；上一轮作者自己 Python 解码器的 420 Alpha 槽 LEFT 基值读取顺序偏差已在 `qnc4_decode.py` 修复并保持全部交叉通过。

## 7 复现

```sh
# 1) 交叉 + fuzz（WSL python3，约 25 s；脚本自动用严格 C99 编译 harness 到 ignored build-qnc4）
python3 -B research/qoi-next/qnc4-spec22/crosscheck_qnc4.py
# 2) Windows 生成 PDF
py -3 research/qoi-next/qnc4-spec22/build_print.py --pdf
# 3) Windows 校验 PDF
$env:PYTHONPATH='bin/qoi-next-research/build-spec16/winpkgs'; py -3 research/qoi-next/qnc4-spec22/validate_pdf.py
# 4) 重新核对 SHA256SUMS
cd research/qoi-next/qnc4-spec22 && sha256sum -c SHA256SUMS.txt
```

## 8 限制

- 仅覆盖 4:2:0/4:2:2 的四个 profile；RGB/RGBA QNC3 与 4:4:4 不在本文（后者用 `QP` 核心规范）。
- 规范是语法+D 语义；§6 的 E 选择仅作兼容性说明，不保证逐字节复现参考编码器（不构成解码器约束）。
- Fuzz 以合法流变异为主（接受率约 7.3%），随机流多为拒绝；未对畸形流的最坏运行时间作上界承诺。
- 422 无原生采集数据（本验证只用合成 raw）；与 QOY 4:2:2 无上游可比性；相关数据/性能证据见 `c99ref21_yuv/REPORT.md`。
- 旧 `QNC3` 流不做直接解码支持（头魔数不匹配）；仅保留重标首 4 字节的兼容说明，不构成对旧草稿的规范承诺。
