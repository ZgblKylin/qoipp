# c99ref12 DIFF_REVIEW：873 → 798 行简化版复核

树 / 任务：tree-12baf26830d48f66，c99-simplify12，共享 task-63。
对象：[qoi_next.h](qoi_next.h)。基线为 round-11 正式 873 行版（[c99ref11/qoi_next.h](../c99ref11/qoi_next.h)），对照拷贝在 ignored `bin/qoi-next-research/build-c99ref12/baseline873/`。

## 身份、计行与编译

- 候选 SHA-256：`D8D2A97724BED62775BA1F0EAEF21D774EA16F4607E8B00CB4CD72905BAB84F0`，与 `bin/qoi-next-research/review-rate11/qoi_next.h` 完全一致；36,425 B。
- 基线 SHA-256：`88ECA7A0AC320258E31383DC08B931F3893864E5F28B4C51C17881B6B00342B8`，39,612 B。
- 原 `count_lines.py` 实测（[results/line_count.txt](results/line_count.txt)）：非空非纯注释 **798** 行，物理 **852** 行；模块 29/66/270/303/130；预算 800，余 2 行。可选 CLI `qnref.c` 117 行不计预算。基线同脚本 873 行 / 923 物理行。
- `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror qnref.c -o build/qnref`：退出 0，stderr 0 字节（[results/compile_strict.txt](results/compile_strict.txt)）。
- `simplify.patch` 对基线工作树的 `git apply --check` 通过；在 ignored 副本上应用后（Windows git 因 `core.autocrlf=true` 写入 CRLF，LF 规范化后）与候选逐字节相同（`cmp` 与 SHA-256 均一致）。
- 差异：17 个 hunk，99 行新增 / 170 行删除，与 `simplify.patch` 的 hunk 头和计数一致；完整 diff 见 [results/diff_c99ref11_to_c99ref12.patch](results/diff_c99ref11_to_c99ref12.patch)，机器审计见 [results/diff_audit.json](results/diff_audit.json)。

## 四项简化的逐项核对

### 1. RGB/RGBA 解码共用输出循环（`qn_rgb_get`）

- 输入分组前缀 `0`→GW、`10`→RUN、`110`→MASK、`111`→COPY 的读取顺序与旧实现相同；MASK/RUN 8 bit 计数、COPY 要求 `y>0 && row<=49152`、RGBA 尾部 1 bit same、RGB 尾部 24 bit 直读均保留。
- RUN 长度 `8*(count+1)` 以 `n > left` 判 `ERR_RUN`，与旧式 `width/8 - x/8` 判界等价（整组 8 像素才进入非尾模式），不会跨行。TAIL 不读组前缀：RGB 读 24 bit，RGBA 读 1 bit；与编码端一致。
- 状态更新：GW 每像素、COPY 每拷贝像素均调用 `qn_note`（`v==prev` 时无操作，等价编码端只对变化像素调用 `qn_code`）；RUN 直接复制 `st.prev` 不改表；MASK/RGBA 尾部经 `qn_gpix` 更新 `color/tab2/prev`，未置位像素不改表。`qn_gpix` 去掉输出参数后调用方统一从更新后的 `st.prev` 取整像素，字节序由 `qn_pack` 与位移一致（4 通道 R,G,B,A；3 通道 R,G,B）。
- **GW 线性逆变换与前缀累加**：旧解码先求逆变换的 `tv=(R-G,G,B-G,A)` 再线性组合为 RGB；候选把步进差分 `d` 先组合 `dR'=d0+d1`、`dB'=d2+d1` 再加到同一行上一像素的实际 RGB 前缀。ZigZag 差值在模 256 加法群中满足 `(R-G)增量+G增量=R增量`（A 原样），整数先加后 `uint8_t` 截断为模 256，故等价；行首及首个像素的预测仍为 0（`left==width && !k`），之后取 `p[j-ch]` 即同一行的上一像素（包括跨组首位）。通道数只读/写 `ch` 个宽度和残差，RGB 不会碰 A。
- 对旧实现删去的仅是重复的分支外壳；`qn_rgb_put` 编码端仅将 `qn_putv` 调用替换为统一 `qn_put`（数值 ≤40 bit），码字选择/成本判定未改。

### 2. 64 位单写位器与扩容溢出保护（`qn_put` / `qn_grow` / 帧尾）

- `QnBW` 去掉仅供统计的 `bits` 字段；`qn_put(uint64_t v,int n)` 一次接收全部字段，保留 LSB-first。关键不变量：进入调用时 `acc` 仅有 `have`（0..7）个残余低位，`have` 最多为 7。
- 所有 **非零** 调用位宽经调用点审计最大为 40 bit（RGBA 字面量 `0xFF` + 32 bit + 8 bit A）；`(1ull<<n)-1` 在 `n<=40` 上求值，随后 `<< have<=7`，最多占 47 bit，不触及 64 位上限。`v==0` 时完全不做掩码/移位（因此一元零串可远大于 32 bit），仅增加 `have` 并按字节吐出零，残余表意不变。原 `qn_put_zero`/`qn_putv` 的分块循环被这个能力取代。
- 帧尾：原 `qn_finish` 在 `have>0` 时写一个含残余位的字节；现编码入口 `if (w.have) qn_put(&w,0,8-w.have)`，恰好把 `have` 补到 8 并走同一个字节发射路径；`have==0` 时不补。`qn_raw(&w,tail,4)` 与 CRC 覆盖范围未变。
- `qn_grow`：初值仍 256 字节；当 `cap - n < extra` 时循环翻倍，新增 `cap > SIZE_MAX/2 → err=1` 防上限回绕；`realloc` 失败仍置 `err`。`qn_put` 在 `err` 后提前返回，`qoi_next_encode` 检查 `ok`/`w.err` 并释放返回 `ERR_CAPACITY`，无部分流泄漏。
- 边界：`n` 上限 40 由源码调用点核查（`qb[k]` 最大 REF17=17、RGBA literal=40；`qn_gamma_put` 的零串为 `k=floor(log2 n)`，行 RUN 的 `n<=65536` 时 `k<=16`；GH 零串 `u[i]>>k<=255`）。UB 风险由 UBSan/ASan 快速验证补充（见 REPORT）。

### 3. gap8 估长与输出共享遍历，I420 不估 gap（`qn_gap` / `qn_block`）

- 旧 `qn_gap_len` 与 `qn_gap_put` 的两遍相同遍历合并为 `qn_gap(QnBW *w,const uint8_t *u,int n)`：`w==NULL` 只返回位数，`w!=NULL` 时按相同顺序 `gamma(g)`（g=零串长度+1）、非零 8 bit 残差。计数公式 `2*floor(log2 g)+1 + 8*非零数` 与原逐项一致。
- `qn_block` 中：`gl` 在 `gap8 ? qn_gap(NULL,ul,n) : 0`；有上一行时 `gu` 同理；`pred_up = gu < gl`。`gap8==0`（RGB/RGBA/I420 路径不会调用 gap；I420 这里即 `gap8=0`）时 `pred_up` 恒 false 且不参与分支，`useup = pu.bits+5 < lp.bits`、`qn_gh_put` 的输出完全不变；`gap8==1`（0x15）时 `gl/gu/pred_up` 与旧值逐位相同，`10u+ (pred_up?gu:gl) < ...` 的选路阈值与 `qn_gap` 实际写入的 `gamma` 位串相同，故输出逐字节相同。
- `gamma_put` 改用统一 `qn_put(w,0,k)`，`k` 最大 16；`qn_gamma_get` 的 `k>16`、gap 的 `g-1 > 剩余`、`u==0` 等合法性检查未动；`qn_gh_put` 的零串/尾调用换成 `qn_put(...,0,...)` 等价。

### 4. 正向映射表共享 + 注释修正（`qn_fmt_flags` / `qn_flags_fmt`）

- 唯一 encode 表仍为 `{0x00,0x24,0x01,0x15}`（RGB24/RGBA32/I420/YUVA420P）；`qn_flags_fmt` 只改为遍历同一 `qn_fmt_flags(i)` 的反函数，4 项一一对应，未知 lf 仍返回 `QOI_NEXT_KEEP`→`ERR_FLAGS`。旧 0x04/0x05/0x0D 与候选 0x1C/0x2C 不在表内，解析即拒绝。
- 仅文档更正：`QOI_NEXT_ROW_RUN` 注释旧写 `0x0D` 改为 `0x15`；文件首行注释改为 experimental simplification。`0x0D` 在候选中只出现于“不是正式入口”的说明。

## 未删除的 Alpha / INDEX2 / REF17 / gap8 / 合法性校验

- 所有 17 个 `QOI_NEXT_*` 错误码出现次数与基线完全一致；17 个 `QOI_NEXT_ERR_*` 均存在。错误优先级/阶段保持：magic/legacy/flags/ULEB/尺寸/raw 限制/语法/尾部长度/补零/CRC/ARG 等容器入口未简化。
- Alpha：`tab2`(7)、`hint`(7)、`0xC0u`(2)、`0xDFu`(1)、`0xE0u`(2)、`0xEFu`(1)、`0xFEu`(2) 计数与基线一致；`0xFFu` 多 1 处是 `qn_gpix` 合并字面量分支后的 `if (b == 0xFFu)`（仅在 RGBA 24-bit 字面量后读 A，对 RGB 不可达）。RGBA 17 bit REF17（旧 hint 同 RGB 匹配）、40 bit RGBA literal、12 bit INDEX2 桶校验、`tab2` 仅 `v!=prev` 写、`color/qoi_slot` 无条件更新均保留；RGB 的 0xFE/3 色字面量、颜色表、命中失败路径保留。
- gap8：`qn_row_get` 中 `bt==15` 分支仍有 `if (!gap8) ERR_GRAMMAR`、`pred && !up → ERR_PREFIX`、`qn_gap_get` 内的 gamma `k>16`/越界/`u==0` 校验；0x01 的 flags7 仍不启用 gap8。
- 旧辅助函数 `qn_finish`、`qn_gap_len`、`qn_gap_put`、`qn_put_zero`、`qn_putv` 是纯重构删除；新增 `qn_gap` 覆盖前两者的两遍逻辑；`qn_gpix` 去掉的 `px` 参数由 `st.prev` 取代，不丢状态。

## 边界与残余风险

- 静态结论是四项简化在 C99 抽象机语义上等价；已通过 `qnref873` 与候选对全部合成/实际用例做双向逐字节对拍，及负向错误码对拍（详见 [REPORT.md](REPORT.md) 与 [results/summary.json](results/summary.json)）。
- 仍需保留的声明：此版仅整图 API 与四种当前布局（RGB24、RGBA32、I420/flags7、YUVA420P/0x15）；不实现 4:4:4/4:2:2、packed/hybrid、通用压缩、C++14 固定历史/流式增量提交、SIMD/CUDA，也不作性能结论。
- 顺带文档勘误（不影响代码）：c99ref11/FORMAT §2 把 RGB 槽哈希写成 `(3R+5G+7B)&63`，漏了 `11*255=53`；代码 `qn_slot` 对 3 通道取 `a=255`，正确为 `(3R+5G+7B+53)&63`。RGBA 的 hint 键是 `(3R+5G+7B)&63`，`qoi_slot` 是 `(3R+5G+7B+11A)&63`。c99ref12 的 FORMAT 副本已更正前一处。
