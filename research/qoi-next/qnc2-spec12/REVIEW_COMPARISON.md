# review-rate12 规范修正对照与成品 PDF 复核（spec13）

范围：只写 `research/qoi-next/qnc2-spec12/`。审阅/实验输入位于 ignored `bin/qoi-next-research/review-rate12/`，只读；未改其他 agent 目录或旧目录；未 `git add/commit/stage`。本文件是 [REPORT.md](REPORT.md) 与 [SELF_AUDIT.md](SELF_AUDIT.md) §8 的对照底稿。

## 1. 审阅输入哈希（实测）

| 文件（review-rate12/） | 字节 | SHA-256 |
|---|---:|---|
| `REVIEW.md` | 4,548 | `0480f27e44bd5ec9ef6286b1edcc369b9e4394ecc9e7e65612ff16524308ee88` |
| `spec.patch` | 15,051 | `8e35a67477a33c4fad66fbab135e9b1ff1d5bb4b41fe3b1c25b10c2220b62329` |
| `QNC2-spec.md` | 24,962 | `fc2eb26801a86f54061649e08143aeb600311f454d830c11fce626190aecbf54` |
| `build_print.py` | 5,879 | `43388c477fa35e41937f5ec2a666a4b72cbf98cbeda1c68e2ade87aa82c9211e` |
| `QNC2-spec.print.html` | 34,757 | `be2a5fa77926bf0f698d8676c138c61e4c5a1886fadcc159d1355c253ff546b0` |
| `QNC2-spec.pdf` | 758,668 | `08d1fc9bf05f50a2f4b261061ac39e0e62e717d1699c8012d2c8c2f2547916a9` |
| `WORKED_EXAMPLES.md` | 6,373 | `73503391cd858f93f68475c6114c5dba2eef18022cf0e931b3762f377e1b6452` |
| `BUILD_INFO.json` | 331 | `5616dc8c25d586301121ddf623f704d7065d6f86f6df78e320ac8eb842ea17e2` |

- `REVIEW.md` 声明审阅版 PDF SHA-256 为 `08D1FC9BF05F50A2F4B261061AC39E0E62E717D1699C8012D2C8C2F2547916A9`，与上表实测一致。
- 审阅目录的 `BUILD_INFO.json`（331 B）不含 `pdf_*` 字段；PDF 哈希以文件实测与 `REVIEW.md` 对照。
- 审阅目录的 `WORKED_EXAMPLES.md` 与 HEAD（20f0cec）相同；`spec.patch` 只含 `QNC2-spec.md` 与 `build_print.py`。

## 2. `spec.patch` 审核

- 在任务起始的干净工作树（HEAD `20f0cec`）执行 `git apply --check --verbose bin/qoi-next-research/review-rate12/spec.patch`：通过，仅列出 `research/qoi-next/qnc2-spec12/QNC2-spec.md` 与 `build_print.py`。
- 应用后两文件与审阅目录同名文件逐字节相等（`QNC2-spec.md` 24,962 B `fc2eb268…bf54`；`build_print.py` 5,879 B `43388c47…211e`）。即审阅目录相对 tracked 的差异恰为该 patch，没有夹带其它修改。
- `QNC2-spec.md` 相对 HEAD 的差异为 15 行替换，逐项分类：
  1. **三处表格竖线转义（功能性修复）**：`u=(q<<k)\|low`、`slot=(b0&31)\|(hi<<5)`、`idx=(b0&15)\|(hi<<4)`；修复 Markdown 表格在未转义 `|` 处分列导致的代码跨度截断，`u>255`、`idx==bucket(v)` 等检查随之恢复。
  2. **头长 L / 图高 H 消歧**：偏移图 `5..L-1`、`L..L+P-1`、`L+P..L+P+3`，头长公式 `L = 5 + len(LEB W) + len(LEB H)`，CRC 覆盖 `[0,L+P)`，校验步骤 4–6 的 `L+4`、`len−L−4`；图高仍是 `H`。
  3. **RUN 组末 left**：明确 RUN“不改 prev 和颜色表，组末照常更新 left”。与 §3.1“完整组无论模式，组末 left=最后输出像素的域值”、§3.2 GW8 的 `left` 推进行为一致。
  4. **MASK 措辞**：bit=0 改为“不改 prev 和颜色表”，等价于 §3.1“不更新”条款的展开。
  5. **LEFT 预测澄清**：`pred=prev`，块首 `prev=(x==0?0:cur[x−1])`、块内 prev=本块前一重建样本；对照 `c99ref12/qoi_next.h` 的 `qn_gh_get`（L454-484：`prev = up || x == 0 ? 0 : cur[x-1]`，`val = (up ? up[x+i] : prev) + qn_unzz(u)`，`if (!up) prev = val`）一致。
  6. **gamma 示例**：`15→0001111` 后原注“（=第一个示例的收尾）”删除；例 E 的 Y 尾部确有 `gamma(15)=0001111`（见 WORKED_EXAMPLES 例 E），注记本身不承载规则。
  7. **ULEB 措辞**：`W` 后“紧接 H”；“头内不另存长度/版本/位长/头 CRC”（与“无 payload_bits/total_length”一致）。
  8. **§6 完整最小流**：新增 RGB24 8×1 全黑 13 B 流 `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E`。实测：`zlib.crc32(514e43320008010100)=0x5e0b2b9f`→u32LE `9f 2b 0b 5e`；`L=7,P=2,T=13`；载荷 `01 00` 位序 `1 0 | 00000000` = RUN 前缀 `10` + `cm1=0`（1 组 8 像素），`prev=(0,0,0)` → 24 个 0x00；`p=10`，末 6 位补零。与既有 `check_examples.py` 的 `RGB24_8x1_black_RUN`（`examples.json`）完全一致。
  9. **`build_print.py` 公式完整性检查**：`visible_stats` 增加两类检查——任一 `<tr>` 渲染结果仍含反引号（说明代码跨度被表格拆断）→ `ValueError('Broken table code span: ...')`；渲染纯文本不含 `u=(q<<k)|low`、`slot=(b0&31)|(hi<<5)`、`idx=(b0&15)|(hi<<4)`、`idx==bucket(v)` 任一 → `ValueError('Missing formula: ...')`。
- 未改动的部分：`QNC2-spec.md` 的 `### 3.4` 至 `## 4.`（798/当前编码选择与优先级）、`## 4.` 至 `## 6.`（I420 与 YUVA 规则）与 HEAD 逐字相同；标题、§1 其余、§2 其余、§3.1–3.3 除上述表格转义外未变。未新增 profile/flags/解码操作码。
- patch 声称的“完整最小示例”在 §6，未新增示例数据文件；`examples.json` 的对应向量早已存在，本轮未改其字节。

## 3. 原稿缺陷与修复后的 PDF 实测

原稿 = HEAD `20f0cec` 的 `QNC2-spec.pdf`（749,982 B，SHA-256 `e6168931723e26971a9170793fc0f84478653df9acf0f64959d36efdd1b3a16a`，2 页）。用 Git 自带 xpdf `pdftotext -enc UTF-8 -layout` 提取：

```text
OLDLINE 82  8..13 Rice k=tag−8 （0..5）  读一元 q =首个 1 之前的 0 个数（ q>255 → ERR_BITS ）；读 k bit 低余数 low；`u=(q<<k)
OLDLINE 140 0xC0..0xDF     17 仅 RGBA — REF17：读 1-bit hi，再读 8-bit 新 A；`slot=(b0&31)
OLDLINE 141 0xE0..0xEF     12 仅 RGBA（0x24）— INDEX2：读 4-bit hi；`idx=(b0&15)
```

即 `|low`、`|(hi<<5)`、`|(hi<<4)` 及其后的 `u>255`、`v=(color[slot].RGB, A)`、`idx==bucket(v)` 校验在旧 PDF 中丢失。修复后同一命令提取（新 PDF）：

```text
NEW 82    14 截断 Rice              读一元 q =首个 1 之前的 0 个数（ q>255 → ERR_BITS ）；读 k bit 低余数 low； u=(q<<k)|low ， u>255 → ERR_BITS
NEW 147  0xC0..0x 17 仅 RGBA — REF17：读 1-bit hi，再读 8-bit 新 A； slot=(b0&31)|(hi<<5) ； v=(color[slot].RGB, A) （R,G,B 取 color[slot]，A 用新值；从未写过的零初始化槽 RGB=0
NEW 151  0xE0..0x 12 仅 RGBA（0x24）— INDEX2：读 4-bit hi； idx=(b0&15)|(hi<<4) ； v=tab2[idx] ；必须 idx==bucket(v) ，否则 ERR_GRAMMAR ；然后 R,G,B,A 取 v。未写过的非 0 槽读
NEW 252  RGB24 8×1 全黑完整流为 51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E 。...
```

（xpdf `-layout` 对长单元格会换行/加空格，上示保留原文；版面完整性另以渲染图核对。）

程序化核对（PDF 页 1 / 页 2 的 PyMuPDF 抽取文本去空白后匹配，全部通过）：

- 页 1：`Rice k=tag−8（0..5）`、`u=(q<<k)|low`、`u>255→ERR_BITS`、`q>255→ERR_BITS`。
- 页 2：`读 1-bit hi，再读 8-bit 新 A`、`slot=(b0&31)|(hi<<5)`、`v=(color[slot].RGB, A)`、`R,G,B 取 color[slot]，A 用新值`；`读 4-bit hi`、`idx=(b0&15)|(hi<<4)`、`v=tab2[idx]`、`必须 idx==bucket(v)，否则 ERR_GRAMMAR`、`R,G,B,A 取 v`、`未写过的非 0 槽读 0→bucket(0)=0≠idx 被拒`；以及 §6 的完整流（大写带空格 `51 4E 43 32 00 08 01 01 00 9F 2B 0B 5E`）。
- 页 1/页 2 的 150 dpi 渲染图（1240×1754）经人工查看：表头、公式、上下标换行均完整，无截断、无越界，共 2 页。

## 4. 成品与审阅版对照

| 项 | 审阅版（review-rate12） | 本次正式重建（tracked） |
|---|---|---|
| `QNC2-spec.md` | 24,962 B / `fc2eb268…bf54` | 24,962 B / `fc2eb268…bf54`（逐字节相同） |
| `QNC2-spec.print.html` | 34,757 B / `be2a5fa7…46b0` | 34,757 B / `be2a5fa7…46b0`（逐字节相同） |
| `QNC2-spec.pdf` | 758,668 B / `08d1fc9b…16a9` | 758,662 B / `5833859e…6bec` |
| PDF 页数 | 2（`/Pages /Count`） | 2（`/Pages /Count`、pypdf `len(pages)==2`、PyMuPDF `pages=2`） |
| 页面尺寸 | 594.95996×841.91998 pt（A4） | 同左；每页 209.89×297.01 mm |
| Producer / Creator | Skia/PDF m159 / HeadlessChrome 159.0.0.0 | 同左 |
| CreationDate / ModDate | `D:20261227175256+00'00'` | `D:20261227202118+00'00'` |
| 页 1 渲染 PNG（150 dpi） | `a42583c1c75c527a748c7a25be68cf19e14858e08680961c8a453dd5a0bf592e` | 同左（逐字节相同） |
| 页 2 渲染 PNG（150 dpi） | `9a4807f2ca8249613112ed2c72f99d9c4567cab692b4af00552afa1dc0836323` | 同左（逐字节相同） |
| `pdftotext -layout` 全文 | 15,610 字符 | 同左（逐字符相等） |
| 每页 PyMuPDF 文本长度 | 7,047 / 7,041 字符 | 同左 |
| PDF Title | UTF-16BE “QNC2 v1 规范：四个正式 profile” | 同左 |

结论：重建版与审阅版在页面内容、文字、渲染像素上完全一致；PDF 二进制差异仅来自 Chrome 的 CreationDate/ModDate（并导致压缩流细节与 6 B 大小差）。PDF 的 SHA 因此必然与审阅版不同，不能以审阅版 SHA 代替成品校验。

本轮 PDF 的 `BUILD_INFO.json`（503 B，SHA-256 `1d37cda174df98d192b35beae23638d968f8b001890a81110be2253fa9639fa8`）记录：`markdown_bytes=24962`、`visible_nonspace_chars=12407`、`cjk_chars=3500`、`ascii_tokens=2083`、`word_equiv_cjk_plus_ascii_tokens=5583`、`md_sha256=fc2eb268…`、`html_sha256=be2a5fa7…`、`pdf_pages=2`、`pdf_bytes=758662`、`pdf_sha256=5833859e…`。

## 5. 表格与构建器检查

- `build_print.py` 正/负向实测：对 HEAD 版 `QNC2-spec.md` 调用 `visible_stats` 抛 `ValueError: Broken table code span: ...`（定位到 Rice 行）；对修订后正文通过。
- 以 markdown-it 分别渲染 `QNC2-spec.md`（4 表 / 22 行）、`WORKED_EXAMPLES.md`（3 表 / 18 行）、`SELF_AUDIT.md`（4 表 / 72 行）、`REPORT.md`（无表）：无任何 `<tr>` 残留反引号，各表行内列数一致；`QNC2-spec` HTML 文本含 `u=(q<<k)|low`、`slot=(b0&31)|(hi<<5)`、`idx=(b0&15)|(hi<<4)`、`idx==bucket(v)`、`L = 5 + len(LEB W)`。
- 附录 `WORKED_EXAMPLES.md` 同步修复：表头代码跨度 `magic|flags|W|H|payload|CRC` 的 5 个竖线转义（此前该表被渲染成 9 列）；头部长度记号 `H=7`/`H+P+4=20`/表头 `H（B）` 改为 `L=7`/`L+P+4=20`/`L（B）`，避免与图高 H 混淆。五个示例的 raw、hex、CRC 未动。
- `SELF_AUDIT.md` 中头部长度记号同步为 L（含 §4 规则表与 §5 D4 的 `len==L+4`），并新增 §8 记录本轮吸收与复核；本文件与 REPORT 也使用 L。
- 未改动 `check_examples.py`、`examples.json`、`crosscheck_ref.py`、`crosscheck_results.json`；重跑后 `crosscheck_results.json` 与 HEAD 字节一致，`examples.json` 内容不变（Windows 重跑写出 CRLF 工作树副本 2,636 B / `0ec1f976…8741`，LF blob 2,545 B / `e2731c58…93eaf4`，`git diff` 为空）。

## 6. 复跑命令与实测结果

```pwsh
# 1) 构建（markdown-it-py 3.0.0；Chrome 159；本机 Python 3.10.11）
python -B research/qoi-next/qnc2-spec12/build_print.py --pdf
# -> markdown_bytes 24962, pdf_pages 2, pdf_bytes 758662, pdf_sha256 5833859e...
# 2) 示例/负向自检
python -B research/qoi-next/qnc2-spec12/check_examples.py
# -> 7 向量 + 负向/边界全部通过；examples.json 未变
# 3) 392+5 交叉（WSL，读取 review-rate11/build/qnref）
wsl.exe -e python3 /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/qnc2-spec12/crosscheck_ref.py
# -> 392/392 + 5/5；crosscheck_results.json 未变
# 4) PDF 文字抽取（Git 自带 xpdf 4.06）
pdftotext -enc UTF-8 -layout research/qoi-next/qnc2-spec12/QNC2-spec.pdf new_layout.txt
# -> 15,610 字符，与审阅版 PDF -layout 输出逐字符相等；两页由换页符分隔
# 5) 逐页渲染（本机无 pdftoppm：uv 临时 venv 安装 PyMuPDF 1.28.2）
#    page.get_pixmap(dpi=150).save(...) -> 1240x1754 PNG，页1/页2 SHA 见 §4
```

## 7. 残余风险与说明

- `pdftoppm` 在本机不可用（Git 仅分发 xpdf 的 `pdftotext.exe`；尝试 GitHub poppler-windows 下载受网络/版本限制未成）。渲染改用 MuPDF 1.28.2（PyMuPDF），与 poppler 属不同渲染器；文本抽取仍用 xpdf `pdftotext -layout`。两者结合确认了公式、分页与像素一致性。
- PDF 的 `CreationDate`/`ModDate` 由 Chrome 生成，引用重建后 SHA 时以本轮 `5833859e…` 为准；审阅版 `08d1fc9b…` 仅作对照。
- `pdftotext -layout` 会把长表格单元格在列宽处换行/插空格；公式子串核对时先按页去空白再匹配，已逐条通过。
- `Title` 元数据为 UTF-16BE 十六进制串；部分解析器（PyMuPDF 1.28.2 的 metadata、pypdf 字符串显示）呈现乱码，但页面渲染/文本正常。
- 规范标题仍为“第十二轮收口草案”（审阅版未改）。改成“第十三轮”会改变 MD/HTML 哈希，并使与审阅版的逐字节对照失效；本轮保持，如需再改由 lead/用户决定。
- 本文件仅记录本轮验收；verify13 已完成独立复核并通过（2026-12-28 回执，未发现需修改点）；流式/flags/编码/性能结论分别归 stream13/perf13 等，不在本报告内。