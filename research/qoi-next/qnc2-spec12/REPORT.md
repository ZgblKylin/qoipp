# SPEC13 报告：吸收 review-rate12 规范修正并复核 QNC2 两页 PDF（task-70）

Timeline：tree-`tree-0d5c83f0c4888f01`，tasks=`spec13`，共享 task-`task-70`。日期：2026-12-28（Asia/Shanghai）。仅写 `research/qoi-next/qnc2-spec12/`；未改旧源码/旧目录/其他 agent 目录；未 `git add/commit/stage`。

## 结论

- **已合入用户审阅补丁**：`review-rate12/spec.patch` 对 HEAD `20f0cec` 干净工作树的 `git apply --check` 通过，只触及 `QNC2-spec.md` 与 `build_print.py`；应用后两文件与审阅目录同名文件逐字节相同（MD `fc2eb268…bf54`、builder `43388c47…211e`）。patch 内容经逐项审核：三处表格竖线转义、头长 L/图高 H 消歧、RUN 组末 `left`、完整最小流示例、HTML 公式检查，另含若干不改变规则的措辞澄清（LEFT `pred=prev`、MASK bit=0 不改 prev/表、gamma 示例注记删除、ULEB/头内字段措辞等）；未改 §3.4 的 798 编码优先级、§4、§5。
- **成品 PDF 已独立核对（不是只改 Markdown）**：重建 `QNC2-spec.pdf` 为 **2 页 A4**（pypdf `len(pages)==2`、`/Pages /Count`=2、PyMuPDF pages=2，每页 594.95996×841.91998 pt = 209.89×297.01 mm），758,662 B，SHA-256 `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec`。逐页 150 dpi 渲染（1240×1754）并人工查看页 1/页 2，表格列与公式完整、无截断。
- **四条关键公式已在成品 PDF 中确认**：页 1 §2 Rice 行 `u=(q<<k)|low` 与 `u>255→ERR_BITS`；页 2 §3.3 REF17 行 `slot=(b0&31)|(hi<<5)`、`v=(color[slot].RGB, A)`、R/G/B 取自 slot 且 A 用新值；INDEX2 行 `idx=(b0&15)|(hi<<4)`、`v=tab2[idx]`、`idx==bucket(v)` 否则 `ERR_GRAMMAR`、未写非 0 槽被拒；§6 新增完整流 `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E`。原稿 PDF（HEAD `e6168931…a16a`）实测在 Rice/REF17/INDEX2 三行分别截断于 `u=(q<<k)`、`slot=(b0&31)`、`idx=(b0&15)`，问题记录与修复证据见 [REVIEW_COMPARISON.md](REVIEW_COMPARISON.md) §3。
- **与审阅版对照**：重建 MD、HTML 与审阅版逐字节同哈希；重建 PDF 与审阅版 PDF 仅 Chrome 的 `CreationDate/ModDate` 不同（审阅版 `08d1fc9b…16a9` / 本次 `5833859e…6bec`），`pdftotext -layout` 全文 15,610 字符逐字符相等，PyMuPDF 逐页文本 7,047/7,041 字符相等，两页 150 dpi 渲染 PNG 与审阅版逐字节相同（页 1 `a42583c1…592e`，页 2 `9a4807f2…6323`）。`REVIEW.md` 声明的审阅版 PDF SHA 与实测一致。
- **构建器检查有正/负向实测**：对 HEAD 版 Markdown 调用 `visible_stats` 抛出 `Broken table code span`；对修订后正文通过；成品 HTML 纯文本含四条公式；scope 内五个 Markdown（含本文与 REVIEW_COMPARISON）的表均无拆列/奇反引号。附带修复了附录 `WORKED_EXAMPLES.md` 表头代码跨度内 5 个未转义竖线（原会渲染成 9 列）并统一头长记号 L→ 见下。
- **自验重跑通过**：`check_examples.py` 全部通过（7 向量 + 负向/边界），`examples.json` 内容未变（Windows 重跑把工作树换行写为 CRLF，`git diff` 为空）；`crosscheck_ref.py`（WSL，review-rate11 `qnref`）392/392 + 5/5 通过，`crosscheck_results.json` 与 HEAD 字节一致。未新增 profile/flags/解码操作码，Alpha 仍候选，未做 SIMD/CUDA/产品替换，也未宣称性能比较。

## 交付与哈希（本轮结束后实测，LF 工作树）

| 文件 | 字节 | SHA-256 | 说明 |
|---|---:|---|---|
| [QNC2-spec.md](QNC2-spec.md) | 24,962 | `fc2eb26801a86f54061649e08143aeb600311f454d830c11fce626190aecbf54` | 审阅版同哈希；内容差异仅为 review 补丁 |
| [QNC2-spec.print.html](QNC2-spec.print.html) | 34,757 | `be2a5fa77926bf0f698d8676c138c61e4c5a1886fadcc159d1355c253ff546b0` | 审阅版同哈希 |
| [QNC2-spec.pdf](QNC2-spec.pdf) | 758,662 | `5833859eda65aa8ddbd1144f3ac639ff42f04b27c37654ddaff5485e83ff6bec` | **2 页 A4**；与审阅版仅时间戳不同（见上） |
| [BUILD_INFO.json](BUILD_INFO.json) | 503 | `1d37cda174df98d192b35beae23638d968f8b001890a81110be2253fa9639fa8` | 字数 12,407 / CJK 3,500 / 词元 2,083 / 词当量 5,583；页数 2；PDF SHA 同上 |
| [build_print.py](build_print.py) | 5,879 | `43388c477fa35e41937f5ec2a666a4b72cbf98cbeda1c68e2ade87aa82c9211e` | 审阅版同哈希；含表格代码跨度/四公式检查 |
| [WORKED_EXAMPLES.md](WORKED_EXAMPLES.md) | 6,378 | `73a275e1623801cb4cda9bee5f32595fe97ac9101f560335a23c9639fdbea297` | 附录：修复表头竖线；头长记号 H→L；示例 hex/CRC 未动 |
| [SELF_AUDIT.md](SELF_AUDIT.md) | 37,185 | 自引用文件不列哈希 | 更新哈希/统计/L 记号，新增 §8 本轮复核（哈希随审阅更新） |
| [REVIEW_COMPARISON.md](REVIEW_COMPARISON.md) | 12,932 | 本轮新增（不列哈希） | 审阅输入哈希、patch 逐项对照、PDF 对照与复跑命令；详细证据以此文件为准 |
| [check_examples.py](check_examples.py) / [examples.json](examples.json) | 20,230 / 2,636 | `d71430cd…d5ea` / `0ec1f976…8741` | 脚本未改；重跑生成 CRLF 工作树（HEAD blob 为 LF 2,545 B / `e2731c58…93eaf4`），`git diff` 为空 |
| [crosscheck_ref.py](crosscheck_ref.py) / [crosscheck_results.json](crosscheck_results.json) | 6,313 / 1,877 | `a46592cf…c34d0` / `5ff5a936…0f45` | 未改；重跑 392/392 + 5/5 后与 HEAD 字节一致 |

`BUILD_INFO.json` 的完整字段：`markdown_bytes 24962`、`visible_nonspace_chars 12407`、`cjk_chars 3500`、`ascii_tokens 2083`、`word_equiv_cjk_plus_ascii_tokens 5583`、`html_sha256 be2a5fa7…`、`md_sha256 fc2eb268…`、`pdf_pages 2`、`pdf_page_count_method "Pages /Count"`、`pdf_bytes 758662`、`pdf_sha256 5833859e…`。

## 修订与验证要点

- **原稿问题（HEAD）**：HEAD 版 PDF `e6168931723e26971a9170793fc0f84478653df9acf0f64959d36efdd1b3a16a`（749,982 B，2 页）的 `pdftotext -layout` 抽取在 Rice 行止于 `u=(q<<k)`、REF17 行止于 `slot=(b0&31)`、INDEX2 行止于 `idx=(b0&15)`；其后的 `|low`、`|(hi<<5)`、`|(hi<<4)`、`u>255`、`v=(color[slot].RGB, A)`、`idx==bucket(v)` 丢失，解码器不能仅凭旧 PDF 还原。原因是源 Markdown 表格中的 `|` 未转义（源文原本完整）。
- **修复后成品**：页 1 含完整 Rice 行及越界检查；页 2 含完整 REF17/INDEX2 行、槽高位、RGB 重建 + 新 A、`tab2` 与 bucket 校验；均经去空白子串匹配与渲染图目视确认。提取排版差异：xpdf `-layout` 会把长单元格换行并插入空格（例如 Rice 行与下一行标签在纯文本里混排），所以匹配前按页去空白；这不影响页面内容。
- **最小流核对**：`51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E` 的 CRC 以 zlib.crc32 复算得 `0x5e0b2b9f`（u32LE `9f 2b 0b 5e`）；载荷 `01 00` 解为 RUN 前缀 `10` + `cm1=0`（1 组 8 像素）× prev `(0,0,0)`，raw 24×00、`p=10`、`T=13`、末 6 位补零；与 `check_examples.py`/`examples.json` 的 `RGB24_8x1_black_RUN` 向量一致。
- **补丁外同步修订**：`WORKED_EXAMPLES.md` 表头 `magic|flags|W|H|payload|CRC` 的 5 个竖线转义（此前渲染该表为 9 列）；`H=7`/`H+P+4=20`/表头 `H（B）` → `L=7`/`L+P+4=20`/`L（B）`，与正文新记号一致；`SELF_AUDIT.md` 规则表与 D4 中头长 H→L（`[0,L+P)`、`len==L+4`）并新增 §8。未改动规范 §3.4/§4/§5 的字节规则与附录示例 hex/CRC。
- **工具说明**：本机无 `pdftoppm`（Git 仅带 xpdf 4.06 的 `pdftotext.exe`；尝试下载 poppler-windows 未成），逐页渲染改用 `uv` 临时 venv 中的 PyMuPDF 1.28.2（MuPDF）在 150 dpi 输出 1240×1754 PNG；文本抽取用 xpdf `pdftotext -enc UTF-8 -layout` 与 PyMuPDF 双重核对。渲染器不同是残余风险之一，但两套渲染器得到的文本一致、且 MuPDF 渲染结果与审阅版 PDF 的渲染逐字节一致。
- **PDF 元数据**：格式 PDF 1.4；Title 为 UTF-16BE “QNC2 v1 规范：四个正式 profile”；Creator `Mozilla/5.0 (Windows NT 10.0; Win64; x64) ... HeadlessChrome/159.0.0.0`；Producer `Skia/PDF m159`；CreationDate=ModDate `D:20261227202118+00'00'`；无加密。部分解析器（PyMuPDF 1.28.2 元数据接口、pypdf 字符串显示）把 UTF-16BE Title 显示为乱码，不影响页面文本。

## 独立复核（verify13 回执，2026-12-28）

verify13 独立复核通过，**未发现需修改点**：

- 成品 PDF sha `5833859e…6bec`，2 页，每页 594.96×841.92 pt。
- PyPDF 抽取确认：Rice `u=(q<<k)|low`、`u>255`、`ERR_BITS`；REF17 `slot` 与 `(color[slot].RGB, A)`；INDEX2 hi、idx、bucket、`bucket(0)=0≠idx`；头长 L、RUN 组末 left、49152 均在成品 PDF 中。
- `QNC2-spec.md` 的 198 个行内 code span 全部可在成品 PDF 文本找到；LibreOffice 独立渲染两页无缺字/截断（与 spec13 的 MuPDF 1.28.2 渲染互为交叉验证）。
- `BUILD_INFO.json` 三个哈希（md/html/pdf）与实际文件一致。
- 用原版 798 解码 `examples.json` 7/7；自写规范 RGB/RGBA 解码器通过 5 个样例（payload_bits 一致）与 15 条实际 RGBA 流；CRC/补零/flags 负向拒绝。

## 未做 / 边界

- 未改 QNC2 外壳、四布局语法、解码操作码；未新增 4:2:2/4:4:4 或任何 flags；未改 `§3.4` 的 798 编码优先级（脚本比对与 HEAD 逐字相同）；未冻结 Alpha 载荷；未做性能计时/速度结论（由 perf13 负责），未做 SIMD/CUDA/产品替换。
- 未重新编译 C 实现、未跑 144 项语料或大图；本轮只重跑规范示例/负向自验与 392+5 交叉。独立复核由 verify13 完成并通过（见本文“独立复核”）。
- 未触碰 `bin/qoi-next-research/review-rate12/`（只读）、旧 `research/qoi-next/*` 目录与其他 agent 目录。构建临时物（渲染 PNG、抽取文本、venv）在 `C:\tmp\spec13` 与 `%TEMP%\spec13-venv`，不在仓库；scope 内 `__pycache__` 已清理。

## 残余风险 / 待 lead 或用户决定

1. **PDF 二进制 SHA 不可与审阅版相同**：Chrome 每次写入 CreationDate/ModDate，本次 SHA `5833859e…` 为正式值；审阅版 `08d1fc9b…` 仅作对照（`REVIEW.md` 声明值，实测一致）。页面内容/文本/像素与审阅版完全一致。
2. **`pdftoppm` 缺席**：以 MuPDF 1.28.2 渲染替代；若验收强制要求 poppler 的 `pdftoppm`，需在具备 poppler 的环境补跑（成品不用重建）。
3. **`pdftotext -layout` 的排版差异**：长表格单元格换行/插空格；关键公式需按去空白子串核对（已通过），排版完整性以渲染图核对。
4. **规范标题仍是“第十二轮收口草案”**：沿审阅版未改；若改为“第十三轮/审阅修订”会改变 MD/HTML 哈希，并失去与审阅版的逐字节对照。是否修改请 lead/用户决定。
5. **独立复核已完成**：verify13 于 2026-12-28 回执通过——PDF sha `5833859e…6bec`、2 页 594.96×841.92 pt；PyPDF 抽取确认 Rice/REF17/INDEX2 全部公式与 `u>255`/ERR_BITS/`bucket(0)=0≠idx`、头长 L、RUN 组末 left、49152；QNC2-spec.md 的 198 个行内 code span 均可在 PDF 文本找到；LibreOffice 独立渲染两页无缺字/截断；BUILD_INFO 三哈希一致；原版 798 解码 examples 7/7，自写 RGB/RGBA 解码器过 5 样例（payload_bits 一致）+ 15 条实际 RGBA 流，CRC/补零/flags 负向拒绝；未发现需修改点。

**task-70 交付完成。**