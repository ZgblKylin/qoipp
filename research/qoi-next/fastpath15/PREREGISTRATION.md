# fastpath15 预注册：简单数据低成本路径判定规则与统计口径（先于覆盖测量冻结）

- 工作树 feat-qoi-next，基线 15b9eee；写入范围 research/qoi-next/fastpath15/ 与 ignored bin/qoi-next-research/build-fastpath15/。
- 参考选择口径：research/qoi-next/c99ref14/qoi_next.h（799 计行正式候选，八布局）的编码器选择。所有“快路径”只允许跳过可证明不影响码流的工作，不允许改变任何一位输出；允许的字节等价实现包括既有 review-rate14 的 common/pruned/combined 线格式不变优化。
- 本文件先于任何覆盖/成本测量写定；冻结哈希与时间见 PREREGISTRATION.sha256 与 prereg_freeze.json。冻结后规则、条件定义、分母与判定不改；只允许在报告中补充实测事实与偏差说明。

## 1. 数据单元与分母

| 布局 | 单元 | 每单元 | 分母（每项） |
|---|---|---|---|
| RGB24 | 8 像素组（qn_rgb_put 的 8 像素循环体） | 固定 8 像素 = 24 B | 组数 = floor(width/8)·height；另计尾像素 width%8·height |
| RGBA32 | 8 像素组 | 8 像素 = 32 B | 同上 |
| I420 | 16 样本块（qn_row_put 的 n=min(16,pw-x) 块）；行包络为行单元 | 完整块 16 B；尾块 1..15 B | 所有平面样本字节 = raw 大小 |
| YUVA420P | 同 I420（rowrun=1 时行包络为常量行/上行两类） | 同上 | 同上 |

- “组/块/样本/字节占比”分别用 count / count·n / count·n·ch 或实际字节数除以同布局、同数据集（full 或 strat）的对应总量。full 集：RGB59、RGBA148、I420 320、YUVA119；strat 集：perf14 的 rgb 12、rgba 32、i420 25、yuva 32。清单取自 research/qoi-next/perf14/manifests 与 perf13/manifests（原始文件 SHA 由清单校验）。
- “旧四布局”指 RGB24/RGBA32/I420/YUVA420P；不把新四布局（I422/YUVA422P/I444/YUVA444P）混入本轮覆盖统计，避免同一样本重复计权。
- 条件按优先级互斥归类时，同时报告“该谓词为真”的边际命中与互斥归类，避免重叠被隐藏。

## 2. 参考选择（c99ref14）与不变量

### 2.1 RGB/RGBA 8 像素组（qn_rgb_put）

1. 逐像素计算 vv={r-g,g,b-g[,a]}、z[j][k]=qn_zz(vv-lv)，更新 lv 为最后像素；对 v!=st.prev 的像素按顺序调用 qn_code（更新 color/hint/tab2/prev，累计 mask、maskCost 与 qc/qb）。
2. up = (y>0 && row<=49152 && memcmp(group, group-row, 8·ch)==0)。
3. 若 mask==0（8 像素全等于组首 st.prev）：执行 run 状态更新，不发射任何位：
   - 若 run==256 先 qn_run_put(w,&run,copy) 把 run 清 0；
   - copy = (ch==4 && up && (!run || copy))；
   - run++。
4. 否则先 qn_run_put(w,&run,copy) 冲刷挂起 run（copy 且 run<=3 发 3·run 位 1=COPY_UP；否则 run>0 发 10 位 RUN；run=0 不发位，清 run）；然后
   - up 为真：发 3 位 111（COPY_UP）；
   - 否则 cg=(ch==4?13:10)+8·Σww[j]（ww=qn_width_val(a[j])）；cg<=maskCost → 1 位 0 加每通道 3 位宽度和逐像素打包残差；否则 3 位 111+8 位 mask+逐有效像素 qc/qb。
5. 每行结束 qn_run_put(w,&run,copy) 冲刷；lv 每行清零；st（color/hint/tab2/prev）跨行保持；width%8 的尾像素逐像素输出（RGB 固定 24 位，RGBA 1 位重复/0+码字）。

关键顺序：mask==0 分支优先于 up；所以“全等于 prev”且“等于上一行”的组按 run 处理，不发 COPY_UP；run 的 256 上限与 copy 更新必须在快路径中逐次保持。

### 2.2 YUV 行包络与 16 样本块（qn_yuv_put / qn_row_put / qn_block）

1. 平面顺序：I420=Y,U,V；YUVA420P=Y,U,V,A（A 全分辨率最后平面）。平面间状态重置（row envelope 独立 flush）。
2. rowrun=1（YUVA420P，0x15）：每行先判常量行（全部样本等于 cur[0]）→kind=2，v=cur[0]；否则 y>0 且 memcmp(cur,up,pw)==0 →kind=1；否则 kind=0。kind 与上一行相同且（kind==1 或 v==rv）则 rn++ 合并；否则 flush 上一段（kind==2：2 位 11 + 8 位 v + gamma(n)；kind==1：2 位 01 + gamma(n)），再开新段。kind==0 行先发 1 位 0 再 row_put。
   - rowrun=0（I420，flags=0）：y>0 时先发 same 位（memcmp(cur,up,pw)==0）；same=1 跳过该行；same=0 或 y==0 进 row_put。
3. qn_row_put：x 以 n=min(16,pw-x) 前进；prev = x? cur[x-1] : 0（每行块独立，不跨行、不跨平面）；ul[j]=qn_zz(cur[x+j]-prev)，prev 更新；ml=OR ul。
   - n==16 且 ml==0：pending++，跳过 qn_block（零残差块）。
   - 否则先 qn_zero_run 冲刷 pending（p>=256：4b 1111+1b 0+8b 255，共 13 位并 p-=256；4<=p<256：13 位；p<4：每块 4 位 0000），再 qn_block。
   - 行末 qn_zero_run 冲刷 pending。pending 不跨行。
4. qn_block（参考）：
   - lp=qn_plan(ul,n)；gap8 为真时先算 gl=qn_gap(NULL,ul,n)。
   - 若 up 非空：uu[i]=qn_zz(cur[x+i]-up[x+i])，pu=qn_plan(uu,n)，useup=(pu.bits+5 < lp.bits)，gu=qn_gap(NULL,uu,n)，pred_up=(gu<gl)。
   - gap8 且 10+(pred_up?gu:gl) < (useup?pu.bits+5:lp.bits)：发 4b 15+1b 1+4b 15+1b pred_up+gap 序列。
   - 否则 useup：发 4b 15+1b 1+qn_gh_put(uu,n,pu)；否则 qn_gh_put(ul,n,lp)。
   - 码流语法与 tag 不变：tag<8 为固定宽度（qn_wtab={0,2,3,4,5,6,7,8}，tag=wv-1，wv=0 时 tag 0）；tag=8+k（k=0..5）为 Rice 商流；tag14 为 (v<4?v+1:12) 变长码。
5. qn_plan 选择（参考精确规则）：
   - m=OR u_i，wv=qn_width_val(m)；best=n·wv，tag=(wv?wv-1:0)；
   - 依次 k=0..5：c=n·(1+k)+Σ(u_i>>k)，严格 c<best 时 best=c, tag=8+k（平手保留较小 tag）；
   - c14=Σ(u_i<4?u_i+1:12)，严格 c14<best 时 tag=14；
   - p.bits=4+best。

## 3. 预注册条件（谓词 + 快路径规则 + 不改变选择的证明要点）

统一要求：任何命中都不得改变“最终发射的函数与位序列”；下述规则只决定跳过哪些估算/选码工作，发射仍调用同一 qn_put/qn_gh_put/qn_gap/qn_run_put/qn_zero_run/qn_rowrun_flush，或发射等价位串。

### C1 连续常量区域（RGB/RGBA）
- 谓词：组内 8 像素全部等于组首的 st.prev（st.prev 为光栅序前一个像素的打包值；初始 RGB=0、RGBA=0x000000FF；跨行保持）。等价 mask==0。
- 规则：先比较第 1 像素与 st.prev，再 memcmp 剩余 7 像素；命中则跳过逐像素 vv/z/zz/pack/qn_code/mask 计算，lv 置为组末像素对应值；随后按参考顺序执行 run==256 预冲刷、copy 更新、run++（不发射位）。命中时不调用 qn_code，也不得更新 color/hint/tab2（全等于 prev 本就无状态变化）。
- 组合：与 C2 同时为真时按 C1（参考 mask==0 优先）；连续多个 C1 组按参考 run 合并，256 组处先冲刷，行末冲刷。
- 省预算：8 像素×每像素 (ch 次减、ch 次 zz/OR、1 次 pack、与 prev 比较)；检测成本：1 次首像素比较 + memcmp(7·ch)。未命中成本：首像素比较（1 次）+ memcmp 通常首字节即失败（若实现只在首像素相等时做 memcmp，未命中多为 1 次比较）。

### C2 整组与上一行相同（RGB/RGBA）
- 谓词：y>0 && row<=49152 && memcmp(group, group-row, 8·ch)==0 && !C1。
- 规则：命中后先 qn_run_put（与参考一致），发 3 位 111，lv 置组末像素值，状态更新为按光栅序对 8 像素逐个 qn_note（v==prev 时为 no-op）——与参考对“v!=prev 的像素 qn_code 末尾 qn_note”的顺序结果相同；prev 结束时等于组末像素；不计算 z/a/ww/cg/maskCost/qc/qb，也不因 up 之外的原因调用 qn_code 的码字构造。
- 组合：C1 优先；C2 不与 C1 重复计发射。
- 省预算：8 像素残差+zz+OR+pack+比较 + 全部改变像素的 qn_code 码字判定（hash 查表、码字构造；qn_note 保留）+ cg/maskCost 计算；检测成本：memcmp(8·ch)（24/32 B）。未命中成本：每 y>0 且 hist 的组一次 memcmp（若按 up 先判还有 memcmp(7·ch) 的重复检测可合并，见报告检测成本）。

### C3 连续多个零残差组（YUV）
- 谓词：连续 ≥2 个完整 16 样本块满足 n==16 且 ml==0（ml=OR qn_zz(cur[x+j]-prev)，prev 为块前一样本）。单块也计边际命中；C3 特指 run≥2。
- 规则：先检测“16 样本全等于 prev”（可用两次 8 字节比较或等价格式检查，注意 prev 在 x=0 时为 0，x>0 时为 cur[x-1]），命中则 pending++ 并跳 ul 构造与 qn_block；非命中才构造 ul 并检查 ml==0。冲刷点严格保持：每个非 pending 块前、行末；p>=256 循环、4<=p<256、p<4 的分档发射保持 qn_zero_run 原函数。连续 run 长度与分档计数需与参考逐块一致。
- 组合：完整零块不进入 qn_block，故与 C4 不重叠；行包络行不计入块。
- 省预算：16×(减法+zz+OR) → 检测比较；发射不变。检测成本：2 次 8B 比较（尾值与 prev 广播）或等价的 16B 常量检测；未命中成本按实现顺序（若先做常量检测，未命中付一次快速检查）。

### C4 极低宽度可确定优于其他候选的残差组（YUV qn_plan，LEFT 与 UP 两个候选）
- 谓词：残差向量 u[0..n-1]（n∈[1,16]）的 m=OR u_i 满足 m<4（每个残差∈{0,1,2,3}）。
- 规则（精确等价于参考 qn_plan，已覆盖平手）：
  - m==0 → tag 0，bits=4（固定宽 0）。
  - 1<=m<=3 且 s=Σu_i<n → tag 8（k=0 Rice），bits=4+n+s。
  - 1<=m<=3 且 s>=n → tag 1（固定宽 2），bits=4+2n（s==n 时 tag 8 与 c14 均为 2n，平手保留更小 tag 1）。
- 证明要点：m<4 时 wv∈{0,2}；初始 best=2n(tag1) 或 0(tag0)。tag 9..13 的 c 均 >=2n（k>=1：n(1+k)+Σ(v>>k)>=2n）；tag8=n+s；c14=s+n（v<4）。s<n 时 tag8=n+s<2n，且 tag14 同值不严格更小；s>=n 时 tag8、tag14 均 >=2n，tag1 保留。m==0 时全部候选>0，tag0 保留。已用独立枚举/随机测试核对该规则与参考 qn_plan 的 tag/bits 一致（见报告）。
- 规则用途：命中时可用“OR+求和”的低成本判定替代 16 次 qn_cost 表读/求和/6 候选比较；仍须调用原 qn_gh_put(qn_put 位流) 输出同 tag 同残差。未命中时按普通 qn_plan；若检测先做 m<4 检查，未命中付一次 16 字节 OR/检查。
- 组合：C4 可作用于 lp 与 pu 的每次 qn_plan 调用（包括 up 候选）；与 C2-Y 重叠时按 C2-Y 的确定性发射，不再做 pu 估算（仍可对 lp 用 C4）。

### C2-Y 整块与上一行相同（YUV 块）
- 谓词：y>0（up 非空），进入 qn_block 的块满足 uu[i]=qn_zz(cur[x+i]-up[x+i]) 全为 0（即 cur[x..x+n-1] 与 up 同段逐字节相同）。
- 规则：
  - n==16 且块已进入 qn_block（即 ml!=0）：uu 全 0 ⇒ pu={tag0,bits4}；lp.bits 对所有 ml!=0 的完整块 >= 4+17=21>9；gap8 最小 10+gb>=11>9。故确定性发射 4 位 15+1 位 1+tag0 4 位（共 9 位），跳过 uu 构造、pu/lp 估算与 gap 估算；仍需先判定非 pending（常量于 prev）并保持 pending 冲刷。
  - n<16（尾块）：uu 全 0 ⇒ pu={tag0,bits4}；useup=(9<lp.bits)；gap8 不能胜出（gu 下界 10+0 与 9/lp.bits 比较；p>4 时只可能经 have_gl 但需 10+gl<best<=9 不可能）。故只需按 C4/普通规则求 lp.bits；若 9<lp.bits 发 4b15+1b1+tag0（9 位）否则发 qn_gh_put(ul,n,lp)。跳过 uu、pu、gap 估算。
- 组合：C3 优先（n==16 && ml==0 的块不进 qn_block）；C2-Y 与 C4 只在尾块 lp 估算上重叠。
- 省预算：uu 的 n×(减+zz) + pu 估算 + gap 估算（参考/剪枝两版均省）；检测成本：一次 memcmp(n)（16 或 tail 长度）。

### C5 行包络（YUV 行级；常量行/上行行）
- 谓词与规则：
  - YUVA420P rowrun=1：常量行（全行样本等于 cur[0]）优先→kind=2；否则 y>0 且 memcmp(cur,up,pw)==0→kind=1。合并/冲刷规则与参考一致：同 kind 且（kind==1 或 v==rv）则 rn++，否则先 flush 旧段（2b 11+8b v+gamma(n) 或 2b 01+gamma(n)），开新段。平面末 flush；不跨平面。
  - I420 rowrun=0：y>0 且 memcmp(cur,up,pw)==0 发 1 位 1 并跳过行；否则发 1 位 0（y>0），进 row_put。y==0 不发 same 位。
  - 快路径只允许把扫描循环换成等价的无副作用检测（如先比较首末/分块比较），分类顺序（常量行优先）与 rn/flush 边界必须保持；常量行的 v 与 gamma 计数不变。
- 组合：进入 row_put 的行才统计 C1-Y/C2-Y/C3/C4 块条件。

## 4. 指标定义（冻结）

- 覆盖率：每个条件/组合在每布局每数据集上的命中数、占对应单元总数比例、占样本/字节比例；full 与 strat 分列；另给逐项分布（min/median/max 或直方图）不做择优。
- 检测成本：用 C 扫描器/微基准在 CPU6 上实测（标注筛选：非独占、轮数、未锁频），报告每单元/每字节指令数与 ns；同时给操作计数模型（memcmp 字节数、比较次数、载入次数）作为与硬件无关的参考。
- 命中后可省选码/估长预算：按参考源码逐项列出被跳过的操作（qn_code 次数、qn_plan 次数、qn_gap 次数、逐像素/逐样本残差迭代次数、表读次数），既报“调用次数”也报“若每次调用按参考实现估算的指令上界”。这些是上界/估算，不当作实测加速。
- 未命中额外成本：按建议的实现顺序（先快检后慢路径）给未命中单元的检测指令/字节模型与微基准；报告快检顺序对命中的影响。
- 理论收益上界：以参考实现每类工作量的固定操作数乘以命中次数，折算相对参考总工作量的比例（不做跨机绝对吞吐推断）；同时给出按 bit 计的输出预算不变声明（所有规则字节等价，不改变码率）。
- 计时（第 B 部分与原型验证）一律标注“筛选”：非独占窗口、给定 rounds/samples/target-ms、CPU6、pin，不进入 gate15 最终验收结论；不与 gate15 最终静默窗口重叠（先经 lead 协调）。

## 5. 验证与判定

- 规则正确性：扫描器对每个进入 qn_block 的 lp/pu 实际残差向量同时运行参考 qn_plan 与 C4 规则，记录 tag/bits 不一致计数（必须 0）；另做 C4 随机/枚举离线核对。
- 发射等价：若实现原型变体，则对旧四布局 full+strat 逐项与原参考（c99ref14 或已证明等价的 combined）编码流做 SHA-256/逐字节比较，并做参考解码回环；不一致数必须 0 才可作为建议上报。
- 结论口径：覆盖率与预算上界只说明机会大小，不能单独宣称提速；命中率高但检测成本高/未命中惩罚大时，报告应给出否定性结论。是否进入正式实现由 eng15/lead 决定；本工作流不改正式参考/规范/暂存。
