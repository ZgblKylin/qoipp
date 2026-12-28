# qnc2-spec14 REPORT：八布局与 copy799 §3.4 合入候选规范（A4 两页复核，verify14 修正后）

- 任务：第十四轮参考/规范工作流 ref14；工作树 `feat-qoi-next`，基线提交 `c339740`。
- 写入范围：仅 `research/qoi-next/qnc2-spec14/` 与 ignored `bin/qoi-next-research/ref14/`、`bin/qoi-next-research/build-ref14/`；未改 `qnc2-spec12/` 等旧目录，未修改顶层 PLAN/README/docs，未 `git add`/`commit`/`stage`。
- 输入：`qnc2-spec12/QNC2-spec.md`（798 行四布局规范）与 `copy799/QNC2-spec-3.4-copy799.md`、`geom13/DESIGN.md`；候选实现 `c99ref14/qoi_next.h`（799 计行）。
- **本段修正（verify14 复核后）**：§6 表 `RGBA32_1x1_INDEX0` 的完整 hex 原缺 1 个载荷字节 `00`（表列 12 B，而 `P=2`、`examples.json`/实际流为 13 B）——已改为 `51 4E 43 32 24 01 01 00 00 90 DC 59 0E`；同时补回“**最终 Alpha 载荷尚未作产品冻结**”、明确 `c99ref14` 为八布局正式参考候选（800 计行预算）、`c99ref12` 为历史四布局基线。已重建 HTML/PDF 并重跑校验；`validate_pdf.py` 新增“§6 Markdown 表逐行独立解码并与 `examples.json` 对账”（11/11），防止只校验 `examples.json` 而漏掉正文表错字。旧 MD/HTML/PDF 哈希（`f079b2f2…`/`aefef61c…`/`d49b6e3e…`）作废，以本报告 §4 为准。

## 1. 结论

**通过。** 规范已写入八个正式 profile（旧四 `0x00/0x24/0x01/0x15` 与新四 `0x41/0x55/0x81/0x95`）、采样几何 bits6..7、全分辨率 alpha 平面、copy799 §3.4 短段 COPY_UP 编码选择、最小流/示例、错误条件与 800 行口径。成品 PDF 实测 **2 页 A4**，Markdown/PDF 公式、全部 15 条 `examples.json` 示例、§6 表 11 条完整流与逐页渲染均通过独立检查；未发现解码必需规则缺失。

| 项目 | 实际结果 | 证据 |
|---|---|---|
| 规范 Markdown | 29,398 B；SHA-256 `13bb1a9bab486f51b7c2eefc40045b04fe24a52b67d788d159fec26f45598e41` | [QNC2-spec.md](QNC2-spec.md) |
| 打印 HTML | 41,801 B；SHA-256 `8894b3d760714e96bc7b488e46f6fa2f6d28ca8a6dc35491bde4572ea599a0df` | [QNC2-spec.print.html](QNC2-spec.print.html) |
| PDF | **2 页 A4**（594.96×841.92 pt/页），873,194 B；SHA-256 `ce2e0cd9ab247dbeb8a6bcbe98b55da91fe961e8e5c09306d0cd65c80adae650` | [QNC2-spec.pdf](QNC2-spec.pdf) |
| 页数三路核对 | pypdf=2、PyMuPDF=2、PDF 原始 `/Pages /Count`=2 | [validation.json](validation.json) |
| Markdown 行内 code span | **460/460** 可在 PDF 抽取文本中找到（去空白归一化后） | [validation.json](validation.json) |
| 关键公式 | 13 项均同时出现在 PyMuPDF、pypdf、xpdf `pdftotext -layout` 抽取文本（含 Rice `u=(q<<k)\|low`、`u>255`、REF17 slot、INDEX2、`all_up`、`COPY_UP`、8 布局 flags、800 行） | [validation.json](validation.json) |
| 示例独立解码 | `examples.json` 15/15；**§6 Markdown 表 11/11** 逐条独立解码且 hex/raw/flags/头长/位长/总长与 `examples.json` 全部一致（新增校验） | [examples.json](examples.json)、[validation.json](validation.json) |
| 参考 C99 交叉 | 896/896 常规用例 + 12/12 目标用例 + 15/15 示例，与 `c99ref14` 参考核心逐字节一致；独立解码器错误 0 | [crosscheck_results.json](crosscheck_results.json) |
| 逐页渲染 | MuPDF 150 dpi，1240×1754；页 1/页 2 已重新查看，无截断/重叠，页 2 末句完整；PNG SHA 页 1 `0db02977…eb1d`、页 2 `5395ccd7…3135b`；字符数 8,599/8,169 | [validation.json](validation.json) |
| 构建器自检 | `visible_stats` 通过：无拆列/奇反引号，全部 HTML 公式存在；Markdown 统计 visible 14,693 / CJK 4,004 / word-equiv 6,587 | [build_print.py](build_print.py)、[BUILD_INFO.json](BUILD_INFO.json) |

## 2. 规范改动摘要

1. **八布局与 flags。** §1 表新增 I422 `0x41`、YUVA422P `0x55`、I444 `0x81`、YUVA444P `0x95`；给出 `cw=ceil(W/sx), ch=ceil(H/sy)` 与各 profile 的平面顺序/字节数（`WH+2cwH`、`2WH+2cwH`、`3WH`、`4WH`）。bits6..7 定义为 SAMPLING（0=4:2:0、1=4:2:2、2=4:4:4、3=保留），并明确只按完整 flags 精确查表：接受恰 8 个值，其余 248 个为 `ERR_FLAGS`；旧 `0x04/0x05/0x0D/0x1C/0x2C` 仍拒绝；`ERR_UNSUPPORTED` 仅用于部分实现。
2. **解码错误顺序/状态。** §1 第 7 步更新成功描述符 `flags`：`0x15/0x55/0x95`→1，其余 0；其余容器、ULEB、CRC、补零、尾随、一次性提交规则不变。
3. **无 alpha flags7（§4）。** I420/I422/I444 共用一节；仅按 §1 表改变各平面 `pw×ph`，块/tag/zero-RUN/语法错误规则不变，三个 profile 均无 gap8。
4. **带 alpha ROW RUN+gap8（§5）。** YUVA420P/YUVA422P/YUVA444P 共用一节；明确 A 为全分辨率 `W×H` 最后平面、straight；几何按 §1 表，其余行包络/gap8 规则不变。
5. **copy799 §3.4（仅编码器 E，解码不依赖）。** RGBA 的 `changes==0` 挂起 RUN 段记录 `all_up`：flush 时 L∈{1,2,3} 且每组均满足 `y>0 ∧ row_bytes≤49152 ∧ 8 像素字节==上一行同 x` → 写 L 个 COPY_UP 前缀 `111`（3/6/9 bit）；否则 RUN（`10`+8-bit cm1，10 bit）；L≥4、任一不匹配、y=0、row_bytes>49152、RGB 均保持 RUN。达到 256 组先 flush。明确 D 同时接受 RUN 与 COPY_UP 等合法表示，旧 RUN-only 流不需要迁移；无新解码操作码，码字/状态更新不变。
6. **示例与最小流（§6）。** 11 行完整流表：3 条旧布局最小流 + 4 条 RGBA COPY_UP（1/2/3 组，p=13/16/19）与 ≥4 组 RUN（p=20）+ 4 条新布局 8×1 全零最小流（I422/I444 p=12；YUVA422P/YUVA444P p=44）；给出 raw 说明、L/P 口径与逐项 CRC。**修正**：`RGBA32_1x1_INDEX0` 原表 hex 少一个 `00`，已补为 13 B `51 4E 43 32 24 01 01 00 00 90 DC 59 0E`；现在 §6 表全部 11 行由 `validate_pdf.py` 从 Markdown 直接抽取并独立解码/对账。
7. **800 行口径（§6）。** 明确去注释后非空白物理行计数（预处理/宏/typedef/表/校验均计），`qnref.c`/测试/规范/构建器不计；记载 c99ref14 候选实测 799 计行（物理 848，余 1，模块 35/62/274/305/123），后续不得突破 800。
8. **状态与范围（本段补回）。** 明确 `c99ref14`（799 计行）为八布局正式参考候选、`c99ref12`（798 计行）为历史四布局基线、**最终 Alpha 载荷尚未作产品冻结**；规范标题由 spec12 的“四个正式 profile（第十二轮收口草案）”更新为“八个正式 profile（第十四轮合入候选）”。

未删解码必需规则；未改 QNC2 外壳、码字、GH/gap8 结构、CRC/填充/尾随错误语义；未新增操作码。

## 3. 两页排版与验证过程

- **首轮**：沿用 qnc2-spec12 的 7.2pt CSS，内容增加后实测 3 页（874,257 B）；第二次收紧字号/间距后仍 3 页（871,854 B），第 3 页仅余最后 **135 字符**（§6 800 行段落尾部）。
- **初版精排**：只调整打印 CSS（`@page` 4mm/5mm、正文 6.35pt、表格 5.72pt、行距与边距），不删除或改写解码规则，实测 **2 页**、869,307 B。
- **verify14 修正后重建（当前定稿）**：补齐 §6 示例缺失 `00`、补回 Alpha 未冻结/基线状态后重建，仍为 **2 页**、873,194 B；最终 PDF 第 1 页 8,599 字符、第 2 页 8,169 字符；重新查看逐页 150 dpi 渲染确认末段完整（结尾“解码器只执行上述语法与结构检查。”）。CSS 字号未再放宽（正文 6.35pt、表格 5.72pt、页边距 4/5mm）。
- **独立检查链**：
  - `check_examples.py`：标准库独立解码器，按规范构建 15 条预期流并逐条解码回 raw，另含 PADDING/CRC/TRAILING/LEGACY/MAGIC/TRUNCATED/flags/INDEX2/tag14/gap8/首行 UP 等负向规则；生成 [examples.json](examples.json)（本段未改）。
  - `crosscheck_ref.py`：调用 `c99ref14` 构建的 `bin/qoi-next-research/build-ref14/qnref` 作为编码器，用独立 Python 解码器验证：8 profile ×14 尺寸 ×8 图案 = 896 用例；COPY_UP/短段/COPY_ROW/REPEAT_RUN 目标 12 例；15 条示例逐字节核对 C99 输出；结果 [crosscheck_results.json](crosscheck_results.json)（errors=[]，by_format 每格式 112；本段重跑一致）。
  - `validate_pdf.py`：pypdf/PyMuPDF/原始 `/Count` 三路页数；A4 尺寸；BUILD_INFO 三哈希；13 条公式在三种文本抽取器中的存在性；460 条 Markdown 行内 code span；15 条 `examples.json` 重解码；**新增 11 条 §6 表 hex 从 Markdown 抽取、独立解码并与 `examples.json` 对账**；150 dpi 逐页渲染；结果 [validation.json](validation.json)（`passed: true`）。
  - `build_print.py`：Markdown→HTML 时检查表格代码跨度未拆列、全部关键公式在 HTML 纯文本中；`BUILD_INFO.json` 记录 MD/HTML/PDF 哈希、页数与词数。
  - 对照 spec12 哈希变化（标题与内容均已变化，且 PDF 含 Chrome 时间戳）：MD `fc2eb268…cf54`（24,962 B）→ `13bb1a9b…8e41`（29,398 B）；HTML `be2a5fa7…46b0` → `8894b3d7…a0df`（41,801 B）；PDF `5833859e…6bec`（758,662 B，2 页）→ `ce2e0cd9…e650`（873,194 B，2 页）。旧目录 `qnc2-spec12/` 未改。

### 复跑命令（WSL 构建 C 参考；Windows 构建/校验 PDF）

```sh
# 1) WSL：先构建 c99ref14 候选 CLI（重复执行安全；只写 ignored build）
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
QN_SKIP_REAL=1 bash research/qoi-next/c99ref14/run_all.sh
python3 -B research/qoi-next/qnc2-spec14/check_examples.py
python3 -B research/qoi-next/qnc2-spec14/crosscheck_ref.py
```

```powershell
# 2) Windows（临时 venv 位于 ignored build-ref14/specvenv）
& bin\qoi-next-research\build-ref14\specvenv\Scripts\python.exe research\qoi-next\qnc2-spec14\build_print.py --pdf
& bin\qoi-next-research\build-ref14\specvenv\Scripts\python.exe research\qoi-next\qnc2-spec14\validate_pdf.py
```

构建前安装依赖：`uv venv bin/qoi-next-research/build-ref14/specvenv`，`uv pip install --python <venv>/Scripts/python.exe markdown-it-py pypdf pymupdf`。Chrome 由构建器调用（`--headless=new`，`--user-data-dir` 固定到 ignored `bin/qoi-next-research/build-ref14/chrome-profile`；支持 `--chrome` 覆盖路径；本机 `tempfile.gettempdir()` 会回退到 worktree 根，故显式改用 ignored build 目录，避免在根产生未跟踪 profile）。逐页 PNG 写入 ignored `bin/qoi-next-research/ref14/render/`，不进入 tracked。

## 4. 交付物与哈希（当前定稿）

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| [QNC2-spec.md](QNC2-spec.md) | 29,398 | `13bb1a9bab486f51b7c2eefc40045b04fe24a52b67d788d159fec26f45598e41` |
| [QNC2-spec.print.html](QNC2-spec.print.html) | 41,801 | `8894b3d760714e96bc7b488e46f6fa2f6d28ca8a6dc35491bde4572ea599a0df` |
| [QNC2-spec.pdf](QNC2-spec.pdf) | 873,194 | `ce2e0cd9ab247dbeb8a6bcbe98b55da91fe961e8e5c09306d0cd65c80adae650` |
| [BUILD_INFO.json](BUILD_INFO.json) | 503 | `190eae4d2237112d12d725aed6ca5da2e9194b9c1f14dee2b73762429c9ac498` |
| [build_print.py](build_print.py) | 6,587 | `a8ee00ca83b83b3d491a656ea00f15fe6d0faa2bd8eff1d70d908ee499c4de80` |
| [check_examples.py](check_examples.py) | 21,813 | `1df17146a25a4174ed8af2ee436bf4d5ff332231bd7417f4a220af55dd6e95fd` |
| [examples.json](examples.json) | 5,958 | `423a2d48b2cc8952af26c951623d496542604ec052665e0f6b50369b3d2fb61c` |
| [crosscheck_ref.py](crosscheck_ref.py) | 9,233 | `241f585555be3e4d7719a0f7086dcc9e0946e1ac8fd2b5fba0e741a1fe2ee98c` |
| [crosscheck_results.json](crosscheck_results.json) | 4,663 | `a42f1c84f7088850011b12f7265d860d97e69a7fd351f32199e96c8b7cfc7803` |
| [validate_pdf.py](validate_pdf.py) | 9,345 | `19bbfb7dbbee17557583ee33acb6c0369ccc2d5dd12f3c40c3a20fffcbc888d9` |
| [validation.json](validation.json) | 3,554 | `f1a7f757d7e93ef867e515c4deb9b83a5c9744085fe29412cf7fa902618369f6` |
| [REPORT.md](REPORT.md) | 本报告 | 自引用不列 |

## 5. 未做 / 残余风险

- **排版密度**：为维持两页，正文 6.35pt、表格 5.72pt、页边距 4/5mm；与 spec12 的 7.2pt 相比明显偏小。若 lead 认为打印可读性优先于两页硬约束，可放宽字号另立页数，或再删非规范性叙述；本轮未删除解码必需规则。
- **PDF 二进制 SHA** 含 Chrome `CreationDate/ModDate`，重建会变化；本报告以当前成品 `ce2e0cd9…e650` 为准，页面内容/页数稳定。
- **独立检查**：逐页渲染只用 MuPDF 150 dpi；文本抽取用 MuPDF、pypdf、xpdf `pdftotext -layout` 三路，但未做 LibreOffice 二次渲染。公式检查按去空白后子串，未做字形级排版比对。
- **工程层未同步**：本轮只更新 C99 参考候选与规范；`research/qoi-next/stream13` 工程层仍是上一轮的四布局/flags 集合与旧 RUN-only 编码输出（正式平面入口仅 0x01/0x15，0x00/0x24 走独立 RGB 流式入口；新四 flags 不在其正式入口表），未实现 copy799 短段 COPY_UP 选择与八布局。流式编码选择与黄金 SHA 的同步列为下一轮工作，不能声称已完成。
- **范围**：未改任何旧规范/PDF；本目录是第十四轮合入参考候选规范，不是顶层正式发布文件。不涉及性能计时、SIMD/CUDA、NV12、packed/hybrid YUV 适配或流式工程层接口。Alpha 载荷尚未产品冻结。
- **scope note**：按用户与 lead 要求仅写本目录及 ignored build/ref14 区域；未 `git add`/`commit`/`stage`。
