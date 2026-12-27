# SPEC12 收尾报告：QNC2 两页规范（task-69）

## 交付
- 规范正文（唯一 normative 源）：[QNC2-spec.md](QNC2-spec.md)（24,854 B，SHA-256 `81be6a7a1ab5d57b76ff049a9b3a378bfbf248583971c9cbc002b7763ac257e3`）。
- 打印稿：[QNC2-spec.pdf](QNC2-spec.pdf) — **实际 2 页 A4**（pypdf `len(PdfReader.pages)==2`，PDF `/Pages /Count`=2；749,982 B，SHA-256 `e6168931723e26971a9170793fc0f84478653df9acf0f64959d36efdd1b3a16a`）；[QNC2-spec.print.html](QNC2-spec.print.html) 可浏览器再打印；[BUILD_INFO.json](BUILD_INFO.json) 记录页数/字数/哈希。**说明：中途草稿确曾为 3 页；把长条示例走查移到附录并收紧行距/字号后，最终产物实测为 2 页，不是 3 页。**
- 两页正文可见文本统计：非空白字符 12,138（CJK 3,448 + ASCII 词元 2,019；词当量 5,467）。排版为 7.2pt 正文 / 6.55pt 表格 / 行高 1.10 / 页边距 6mm、7mm——为两页目标的紧凑技术排版，未删解码规则。
- 附录（不计两页正文）：[WORKED_EXAMPLES.md](WORKED_EXAMPLES.md)（例 A–E 完整流、逐 bit 手算、位序图、payload/CRC 结构、短尾 gap8 向量）；[SELF_AUDIT.md](SELF_AUDIT.md)（逐规则审计、来源哈希、差异登记、未决/限制）。
- 自验：[check_examples.py](check_examples.py) + [examples.json](examples.json)（7 个例/附加向量 + 负向）；[crosscheck_ref.py](crosscheck_ref.py) + [crosscheck_results.json](crosscheck_results.json)（392 条随机小流 + 5 条行捷径定向流）。

## 覆盖
仅四种正式 profile：RGB24 `0x00`、I420 `0x01`（flags7：GH/短尾 GH、Rice 标签 8..13、标签14 截断、zero-RUN、UP、行 COPY）、RGBA32 `0x24`（64 槽+hint+REF17+INDEX2 第二 256 槽）、YUVA420P `0x15`（ROW RUN + 四平面 gap8）。正文 §1–§5 覆盖 magic、layoutflags、最短 ULEB128 宽高、头长、LSB-first、整帧末补零、尾 4B CRC32 范围与校验顺序/错误、全部 QOI 码字/优先级/cost、行/块/短尾规则、合法性边界；§6 给示例指针与冻结声明。`0x04/0x05/0x0D/0x1C/0x2C` 明列历史/实验非正式，正式核心 `ERR_FLAGS`；4:4:4/4:2:2、NV12、packed/hybrid 未定义；最终 Alpha 载荷未产品冻结；无性能结论。

## 独立审阅结果（均为 2026-12-27 消息）
- **c99ref12**：`c99ref12/qoi_next.h` 与 `review-rate11/qoi_next.h` 同哈希 D8D2…84F0；静态复核四项简化未发现相对 c99ref11 的语义差异；通读 QNC2-spec.md 全稿，**未发现字节语义/解码歧义错误**。建议 §1 补 API 顺序三点（d/out_pixels 空指针、out_format 校验、payload_bytes>2^61−1）已采纳。其 FORMAT 已更正 RGB 槽哈希为 `+11·255=+53`。
- **verify12**：以冻结 873 与 798 两个独立 C 驱动解码 WORKED_EXAMPLES 的 A–E 及 W=15/H=1 短尾 gap8 向量，**全部 ret=0、raw 全等**；旧/新规范编码器重编码均逐字节等于所列 hex；§2 gamma、§3.1 槽哈希/更新优先级、§3.3 码字表、§4 首行 inner15 先 GRAMMAR 再 inner0..14 PREFIX、§5 行包络/gap8/gamma/短尾、§1 校验顺序与两版代码一致，**未发现解码不确定性或矛盾**。三点措辞精确化（NULL 参数不写 d/*out；RUN token 10 bit 覆盖 1..256 组；hint 覆盖 RGBA 编码器全部 v≠prev 普通/显式路径）及 GW8 域值改名已采纳。
- 结论：两位审阅者无剩余语义/解码分歧；其后仅按建议改措辞，不改字节语义。最终哈希见 §1。

## 源文档勘误/冲突（SELF_AUDIT §5 详列，均未改旧文件）
1. `c99ref11/FORMAT.md` §2 的 RGB 槽哈希漏 `11·255`：应为 `(3R+5G+7B+53)&63`（代码 + rgb8 FORMAT 为准；c99ref12 已确认并更正其 FORMAT）。
2. `rgba11/FORMAT.md` §8 v3 的 raw 第二像素写 `0x65`，但所列 18B/49bit/qoi_index2=1 流与统计对应 `A=0x41`（十进制65）；`qnref` 与 `rgba11_tool_ref` 均证实：0x41→`514e433224030180055816c43d01a7773d86`（18B/49bit），0x65→`514e4332240301800558566601db2c0b22`（17B/45bit，旧 INDEX 命中）。规范例 D 用 0x41。
3. `yuva11/FORMAT.md` §3.2 括注“gap8 对短尾不可能更短”不成立：W=15,H=1,Y=`[0×14,128]`，U/V/A=0 → GH tag14 30 bit vs gap8 25 bit；`qnref` 实际输出 `514e4332150f01fec3ff0f70800304407fdd7c`（19B，p=59）且短尾首块确为 gap8；规范 §5 E 明确所有短尾都参与 gap8 比较。
4. 历史容器/当前正式 C99 的边界差异（非正式 profile 集合、ERR_UNSUPPORTED、旧 magic 列表含 QNRY、零载荷字节参考返回 ERR_LIMIT、行数 873 vs 798）均登记并按当前正式 C99 采用。

## 自验数字
- `check_examples.py`：7 个正向量全部与正式 `qnref` 输出 hex 相等、独立解码 raw/bit 长核对；负向覆盖 PADDING/CRC/TRAILING/FLAGS/LEGACY/MAGIC/TRUNCATED、I420 首行 inner15 顺序、YUVA 首行 pred=1、合法非最短 gap8、gap8 u==0/零段越界、tag14 转义 u<4、INDEX2 未写槽、RGB INDEX(EMPTY)。
- `crosscheck_ref.py`：392/392（每 profile 98）+ 5/5（RGB/RGBA COPY_UP、I420 COPY_ROW、YUVA REPEAT_RUN、YUVA CONST_RUN y0×2）逐字节通过。
- 未做：全量语料/性能/SIMD/CUDA/新 C 编译；不把自验等同于审阅者的全量测试；详见 SELF_AUDIT §3/§6。

## 范围与状态
仅写 `research/qoi-next/qnc2-spec12/`；未改旧文档/代码；未 `git add/commit/stage`；ignored/临时数据仅在 WSL `/tmp/spec12`，本 scope 内无构建残留（`__pycache__`/临时脚本已删）。
**task-69 完成。**
