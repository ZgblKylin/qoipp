# qnc3-spec16 REPORT：QNC3 v1 两页规范与独立解码交叉（第16轮，verify16 修订后）

- 任务：第16轮规范与独立解码验证（agent `spec16`，task-95）；工作树 `feat-qoi-next`，工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`。
- **verify16 修订（本段）**：按 lead/verify16 发现，修订 `QNC3-spec.md` §1 容器错误优先级措辞（`size<4`→TRUNCATED；`size≥4` 先验 magic，错误→MAGIC（含 4≤size≤13）；magic 正确后才 `size<14`→TRUNCATED；随后 hflags/fmt→FLAGS 等），并新增 6 条头优先级手写非法流交叉（magic len4/len8、magic 与 flags 同错 len14、header len3、len13 magic 正确、len13 hflags=1）。重新生成 HTML/PDF（仍 2 页 A4）、BUILD_INFO/validation；旧 md `8930bb44…e1280`/PDF `8e63dfe7…1c25e` 作废，以本报告 §5 为准。
- 写入范围：仅 `research/qoi-next/qnc3-spec16/`（新增）与 ignored `bin/qoi-next-research/build-spec16/`（临时 C harness、Python venv/winpkgs、渲染 PNG、工作流中间文件）；未修改 `c99ref16/`、`qnc2-spec14/`、perf14、原型或 plan；未 `git add`/`commit`/`stage`。
- 参考头文件：`research/qoi-next/c99ref16/qoi_next.h`，SHA-256 `b4ceaba4b61ee0a9597be3b9fbe6c68e636883d757fcb3e546572a56ff01f88f`（本任务开始时、PDF 构建时和结束时三次核对一致）；`count_lines.py` 计 **724 counted 行**（模块 api/swar/rgb/yuv/container = 33/162/265/213/51；`wc -l` 物理 771 行；`count_lines.py` 打印 physical 772 是 `split('\n')` 计入末尾空串，非多一行内容）。本报告与规范均基于此最终版本。

## 1. 结论

**通过。** 规范 `QNC3-spec.md` 覆盖容器（含 verify16 修订后的固定错误优先级）/四布局 raw、16 样本共享残差块全部 tag 0..15 的真实语义（YUV 的 13/14/15 为 ESCAPE2/4/3，RGB/RGBA 的 tag13 为 CONST、14/15 拒绝）、YUV 32×2 宏组与 RGB/RGBA 16×1 宏组的全部 token/子类/位域、跨行游程、A 子头的 4 种模式及边界偏差、B2R 区域 op、cache 初值/更新、严格校验与错误码，并区分 D 解码规则与 §6 E 编码器选择。**PDF 实测 2 页 A4**；独立 Python 解码器按规范编写，与 `c99ref16` 参考编码器 **826 条流逐字节一致**，另有 24 条手写合法流与参考 C 解码器逐字节一致、49 条非法流与参考 C 错误码一致，errors=[]。未发现参考实现的解码正确性 bug；发现 3 处注释/实现不一致（见 §4）和 1 处仅编码器代价估计偏差（见 §4.5），均未修改 `c99ref16`。

| 交付物 | 结果 |
|---|---|
| 规范 Markdown | 20,913 B；SHA-256 `aeddddac7f595792ab18370ff0b969df3370d6583e5b4fb9024c8ed1eac3558a` |
| 打印 HTML | 27,232 B；SHA-256 `51fbf5419573fef34e0960fa041215547a0b4b5e9b94a27ec463382e1df504ed` |
| PDF | **2 页 A4**（594.96×841.92 pt/页），515,459 B；SHA-256 `5e0c58d7bd6728c248964f2acc6bf4d98b1b7e812b9315fc3e909be14962fd24` |
| 页数三路 | pypdf=2、PyMuPDF=2、PDF 原始 `/Pages /Count`=2 |
| PDF 文本/公式 | pypdf 与 PyMuPDF 抽取均含全部检查公式；190/190 条 Markdown 行内 code span 在 PDF 抽取文本中可找到（去空白归一化）；末句存在 |
| 独立解码交叉 | 826/826 参考编码流逐字节匹配 raw（RGB24 196、RGBA32 245、I420 162、YUVA420P 223）；24/24 手写合法流与 C 解码器一致；49/49 非法流错误码与 C 一致；errors=[] |
| 覆盖 | YUV 两 profile tag 0..15 全出现；RGB/RGBA tag 0..13 全出现；YUV/RGB kind 0..3；RGB sub 0/4；A 子头 am 0..3（am=3 k=0/1/2 均覆盖）；四种 run 方向；yconst/yconst+achg/leftzero+achg/yup+achg/yup；B2R 六类 op INDEX/DIFF/LUMA/RUN/FE/FF；pred/apred LEFT/UP |

## 2. 规范内容与两页排版

- 结构：§1 容器 14 B（`QNC3`/fmt/hflags=0/W,H u32le）、四 profile raw 布局、错误码与固定先报先得顺序（`size<4`→TRUNCATED；`size≥4` 先 magic（4≤size≤13 亦先 MAGIC）；magic 正确后 `size<14`→TRUNCATED；随后 hflags/fmt 等）；§2 共享残差块（tag 0..15、offset-binary、位图 LSB-first、短尾 `ceil(n*w/8)` 与高位忽略、异常字节）；§3 YUV 宏组（几何、LEFT/UP 块首基值、kind 00/01/10/11、短组、A 子头 am=0..3）；§4 RGB/RGBA 宏组（颜色变换、prev/cache、kind 00/01/10/11 sub 0/4、B2R op 表、cache 规则）；§5 严格失败与必须容忍点；§6 E 编码器选择与计行口径。
- D/E 区分：全文未标 E 的规则均为 D；§6 为 E（预测/代价、tag 选取、短组/子头/区域选择、挂起 run 等），并明确解码器不校验语义性零游程/UP 是否真等于左/上、不校验最小性/代价。
- 排版：A4、页边距 5/6 mm、正文 8.0pt、表格 7.0pt（相对于 QNC2-spec14 的 6.35/5.72pt 更易读）；verify16 修订后仍 2 页恰好放下；PyMuPDF 150 dpi 渲染并人工查看两页：页 1 满页，页 2 满页无截断/重叠，末句“以上均以正文 D 规则为准。”完整。页字符数：PyMuPDF 5789/6319，pypdf 5832/6394。
- 构建：先在 WSL Chromium 试验发现其无中文字体（PDF 仅 Liberation/Adwaita），改由 **Windows Python 3.10 + Windows Chrome（Microsoft YaHei/Consolas/NSimSun，含一个 Type3 fallback）** 构建最终 PDF；`validate_pdf.py` 在 Windows 上同时用 pypdf 与 PyMuPDF 校验并渲染，结果 [validation.json](validation.json) `passed: true`。`BUILD_INFO.json` 记录 MD/HTML/PDF/参考头 SHA 与页数。
- 验证项：pypdf/PyMuPDF/raw Count 三路页数=2；A4；BUILD_INFO 哈希与当前 MD/HTML/PDF、参考头 SHA 匹配；表单/公式（`popcount(a0&0x3C)`、`h16=b0+b1·256`、`h24=b1+b2·256+b3·65536`、`h=(3R+5G+7B+11A)&63`、`724计行` 等）两种抽取均通过；190 条 code span 无缺失；末句存在；150 dpi 页面 PNG SHA：页1 `8adaa4231bcfd6d1863aa2b8e9956cba6160cea04b6781190afb052e598a831a`、页2 `bab7d7ae5a619f0dfd572e832019f94ef743d1d66845b18237a8a85f8786c034`。

## 3. 独立解码器与交叉结果

- 独立实现：[qnc3_decode.py](qnc3_decode.py)（标准库 Python，从规范文本重写；未移植/复用 C 代码逻辑；提供 `parse_header`、`decode`、`DecodeError` 与可选命中统计）。异常码映射：ARG/MAGIC/TRUNCATED/FLAGS/DIMENSIONS/LIMIT/GRAMMAR/TRAILING（对应头文件 `QOI_NEXT_ERR_*` 数值 1/2/9/4/8/7/6/10；参考解码器不返回 LEGACY/UNSUPPORTED/PADDING/CRC/BITS/PREFIX/RUN）。
- 交叉脚本：[crosscheck_ref.py](crosscheck_ref.py) 编译/调用临时 C harness（`#define QOI_NEXT_IMPLEMENTATION` 包含只读参考头，调用 `qoi_next_encode` / `qoi_next_decode`）；结果 [crosscheck_results.json](crosscheck_results.json) `ok: true`、`errors: []`。
- **参考编码流（826 条）**：输入覆盖 18 组宽高（含奇宽奇高、15/16/17/31/32/33/47/48/49/63/64/65、高 1..17、33×17）、每布局 8–12 种图案（随机/小值/平色/行常量/上行复制/渐变/稀疏/调色板/垂直相关/alpha0 隐藏 RGB 与 YUV/aconst/arand/yuva 行复制/alpha 上行等）；另加定向用例：YUV 四个 profile 的 tag 1..15 强制样本、RGB/RGBA 颜色/alpha tag 1..13 强制样本、YUV 与 RGB/RGBA 超长 LEFT/UP 游程（触发 ext 字节）、YUVA yconst/yup/leftzero 与 achg 组合、A 子头 am=0/1/2/3（含 k=1/2）、RGB/RGBA UP 预测与 RGBA apred=UP。四布局全部逐字节匹配 raw；计数 RGB24 196、RGBA32 245、I420 162、YUVA420P 223（合计 826）。
- **覆盖率（解码器统计）**：tags 出现集合 RGB24/RGBA32 = {0..13}，I420/YUVA420P = {0..15}；YUV kind `{0:346,1:136,2:294,3:350}`，RGB kind `{0:939,1:48,2:104,3:1383}`，sub `{0:844,4:539}`；run_dir `{RGB_LEFT:48, RGB_UP:104, YUV_LEFT:101, YUV_UP:35}`，run_ext `{RGB:5, YUV:4}`；A 子头 `{0:58,1:59,2:188,3:195}`，am=3 k `{0:1,1:28,2:166}`；short_flags `{yconst:142, yconst+achg:106, leftzero+achg:2, yup+achg:42, yup:2}`；B2R ops `{INDEX:2324, DIFF:21, LUMA:179, RUN:2504, FE:484, FF:485}`；块预测 `{LEFT:4379, UP:246}`；rgb_pred `{LEFT:1307, UP:476}`；rgba_apred `{LEFT:618, UP:226}`；RGBA 正常隐式 alpha 260 组、sub0 844 组。
- **手写合法流（24 条）**：逐条交给参考 C 解码器与独立 Python 解码器，输出 raw 完全一致，且参考 C 返回 OK；包括 1×1 最小 RGB/RGBA 正常/RGBA sub0、最小 I420/YUVA、I420 16×1 yconst 缺失段字节任意、I420 n=0 字段 pred=1/tag15 任意、YUVA kind2 yup（I420 与 YUVA achg=0，编码器通常不产生）、am=0 在 gy>0、am=3 空槽 mask、am=2 bits22..23 非零、am=3 未用高位非零、am=3 k=0 边界、固定宽/ESCAPE2/tag10 奇数 nibble 的尾部填充位非零、RGB/RGBA run count1、YUV count31+ext0、RGB count63+ext0、B2R RGBA 全 6 类 op、B2R RGB 5 类 op、B2R 跨两行区域用 RUN 输出 32 像素。
- **手写非法流（49 条）**：Python 与参考 C 返回**相同错误码**（含容器/头：EMPTY→TRUNCATED、bad MAGIC、header 截断、hflags、fmt、width0/65536、trailing、payload 截断；以及 verify16 新增的 magic 优先级：`QNC2` len4/len8→MAGIC、len14 bad magic 同时 bad fmt/hflags→MAGIC、len3→TRUNCATED、len13 magic 正确→TRUNCATED、len13 magic 正确且 hflags=1→TRUNCATED；块：RGB tag14/15、sparse pos≥n、bitmap 全 0/bit≥n、sparse2 p1≤p0/p1≥n；YUV：kind2 保留位、I420 achg、yup+yconst、yup 在 gy0、I420 kind3、kind3 截断、am0 gy0、am0 非零、am1 a0≠1、am2 截断、am3 mask0、am3 k=4；运行：YUV/RGB count0、YUV UP 在 gy0、YUV/RGB run 越界；RGB/RGBA：normal bit15、sub0 保留位、B2R cntg=0、FC/FD、RGB FF、B2R 过冲、B2R cntg 越界、B2R 无 op）。

## 4. 规范/实现注释不一致（以实际行为为准，未修改 c99ref16）

1. **cache 更新注释**：头注释（第35行）“updated by ... every group's last pixel”对 RGB/RGBA 的零游程 token 不成立——代码在 `01/10` 游程整段结束时仅用最终 `prev` `qn_cache_note` 一次（`qoi_next.h:447`；编码器 `:363,:368` 同样），UP 游程中间组末像素不记入 cache。规范 §4 与 §5 已按实际行为写明（“仅一次”），并用独立解码器在包含 UP 游程的编码流上验证通过。
2. **A 子头 am=3 的 k(1..2) 注释**：头注释（第26行）写 `3=4b mask + k(1..2) 5b fields (2 B)`；实际解码逻辑 `mask=a0>>2` 把 bits6..7（第一个字段低两位）也纳入 `mask` 变量，`k` 只数 bits2..5。因此当 **bits2..5 全 0、bits6..7 非零**（如 a0=0xC3）时 k=0 仍被接受：读 b1、无任何字段、四槽全按 LEFT 填充；参考编码器从不产生该情形。这是解码器的“过接受”边界，不影响参考编码流，但会使非法/保留位流被接受。规范 §3（am=3）与 §5 已按实际行为记录；手写流 `quirk/YUVA-am3-k0` 已证明参考 C 解码器确实接受且输出全零，独立解码器一致。若未来决定收紧，应同时改头文件并把该流转为非法；本轮按用户要求不改实现，仅明确记录。
3. **“strict ... reserved fields fail”注释过强**：头注释（第38行）称 reserved fields fail；实际必须容忍/忽略的位包括：YUV A 子头 am=2 的 ah bits22..23、am=3 的 k=1/0 未用高位、am=3 对 n=0 槽置位时仍消耗并丢弃的 5-bit 字段、YUV n=0 槽的整 5-bit 字段、yconst 缺失段字节、固定宽/ESCAPE/SPARSE-SMALL 末字节未用高位与 tag10 奇数残差高 nibble（最后两项在头注释第18行已说明）、以及上述 k=0 的 am=3。严格项（RGB normal bit15、RGBA sub0 bits18..23、YUV kind2 bits5..7、YUV A am3 `(a0>>2)==0`、位图超出 n 的位=0 等）已在 §5 分列；独立解码器与参考 C 的错误码/输出一致性覆盖了这些分支。
4. **“YUVA A unchanged”措辞**：YUV kind 00/11 的“A unchanged/A 保持”在实现中是 A 行按行首 LEFT 值 `pa0/pa1` 常量填充，而不是逐像素保留任意原 A；只有当编码器判断 A 恰好等于左常量时才等价。规范 §3 按代码写明 `pa0/pa1` 填充语义。
5. **仅编码器（E）代价估计偏差（非解码问题）**：B2R 区域打开的代价比较用 `rqc=rqlen+2`，但若区域关闭时仍有挂起 RUN，`QN_RQ_CLOSE` 会再写 1 字节 RUN，实际区域字节数比估计多 1；例如 RGB 16×1 的 tag9 稀疏样本组（G 仅一个非零残差）因该偏差被编码为区域（`c0 7f cd`）而非正常组。流仍完全合法，参考 C 与独立解码器均正确解码；规范 §6 的 E 描述保留“按代价开关”，未把该偏差写成 D。若后续轮次希望改善编码率/可预测性，可考虑修正代价（不影响互操作）。

未发现导致合法流解码不一致或错误码不一致的实现 bug；826 条编码流 + 24 条合法手写流全部通过，49 条非法流错误码全部一致。

## 5. 交付文件与哈希

| 文件 | 字节 | SHA-256 |
|---|---:|---|
| [QNC3-spec.md](QNC3-spec.md) | 20,913 | `aeddddac7f595792ab18370ff0b969df3370d6583e5b4fb9024c8ed1eac3558a` |
| [QNC3-spec.print.html](QNC3-spec.print.html) | 27,232 | `51fbf5419573fef34e0960fa041215547a0b4b5e9b94a27ec463382e1df504ed` |
| [QNC3-spec.pdf](QNC3-spec.pdf) | 515,459 | `5e0c58d7bd6728c248964f2acc6bf4d98b1b7e812b9315fc3e909be14962fd24` |
| [BUILD_INFO.json](BUILD_INFO.json) | 659 | `b2f5aab3000442ac34f902a833af551d0d3c2840ac786cdbc5209159ea02a9ac` |
| [build_print.py](build_print.py) | 6,763 | `3bd5a3216aad4be6f03706e6c73e4f0f37ce742792dfe7db10ae513af7dcca5d` |
| [validate_pdf.py](validate_pdf.py) | 5,840 | `573ff16b75789876fb43d48aa408510428e063a578f04e70832893843dfbd90d` |
| [qnc3_decode.py](qnc3_decode.py) | 30,194 | `c06c899749cea4a7da58760d02cf766d3bda3844ba21eee16f974ae640e4f6d6` |
| [crosscheck_ref.py](crosscheck_ref.py) | 40,908 | `6cca6615b5bb3055178ae5d667d4b01fa405fe642ddb3a34b4b2d4e676a60590` |
| [crosscheck_results.json](crosscheck_results.json) | 5,527 | `7c9bc9028d68f7cbc81e3b900d9b3db1973914aef68475ec01cb7b7c811ce57c` |
| [validation.json](validation.json) | 4,105 | `6d92a5635d047537c248ab1ee18dda519254fc7c46a564ac4ae30655cb060f5c` |
| [REPORT.md](REPORT.md) | 本报告 | 自引用不列 |

注：`crosscheck_results.json` 的计数：`encoded_cases=826`、`handcraft_cases=73`、`total_cases=899`、`errors=[]`；PDF 的 SHA 会随 Chrome 重建时间戳变化，内容/页数稳定的验证记录在 `validation.json`。

## 6. 复跑命令与范围说明

```sh
# WSL：编译只读参考头的临时 harness（写 ignored build 目录）并跑独立解码交叉
cd /mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next
gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Werror -Iresearch/qoi-next/c99ref16 \
  bin/qoi-next-research/build-spec16/qnc3_harness.c -o bin/qoi-next-research/build-spec16/qnc3_harness
python3 -B research/qoi-next/qnc3-spec16/crosscheck_ref.py
```

```powershell
# Windows（py -3；依赖 markdown-it-py/pypdf/pymupdf 放在 ignored build-spec16/winpkgs；Chrome 路径默认 C:\Program Files\Google\Chrome\Application\chrome.exe）
$env:PYTHONPATH=(Resolve-Path 'bin/qoi-next-research/build-spec16/winpkgs').Path
py -3 -B research/qoi-next/qnc3-spec16/build_print.py --pdf
py -3 -B research/qoi-next/qnc3-spec16/validate_pdf.py
```

`build_print.py` 可用 `--chrome` 覆盖浏览器；本机 WSL Chromium 缺少中文字体，因此最终 PDF 必须用 Windows Chrome 构建（否则中文变成空白且 pypdf 抽取出现 NUL；该失败模式已排除）。临时 C harness、venv/winpkgs、渲染 PNG 与中间流位于 ignored `bin/qoi-next-research/build-spec16/`（`crosscheck/`、`render/`），可按需清理。

范围/残余风险：本轮只做规范、PDF 与独立解码交叉，未跑真实图片集全量、未做性能计时、未改工程流式实现；交叉集为合成/定向用例（826 编码流 + 73 手写流），覆盖全部 tag/kind/子类/op 语义而非穷举所有字节组合；未验证其他独立实现。若 `c99ref16/qoi_next.h` 后续再修改，需重新核对 SHA、重建规范与交叉。