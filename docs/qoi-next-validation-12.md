# QOI Next 第十二轮验证：798行C99吸收、Alpha失败逐块诊断与C++14固定历史工程层

本轮按 `review-rate11` 的建议收口：**接受并独立复核用户的798行C99简化版，保持四种正式码流语义与800行预算；固定历史/显式workspace/流式输入输出/增量CRC/最终提交明确放在C++14工程层**。不再新增通用压缩机制，Alpha载荷仍不冻结，SIMD/CUDA继续暂缓。旧119+第十一轮25均为设计集；本轮另取得4项真正独立的自然照片抠图/天文透明贴图小样本，但只有4项，不能代表自然透明总体。全部码流结果来自实际完整流，不含性能/吞吐结论。

子报告：[c99ref12](../research/qoi-next/c99ref12/REPORT.md) · [round12-verify](../research/qoi-next/round12-verify/REPORT.md) · [alpha-rgba12](../research/qoi-next/alpha-rgba12/REPORT.md) · [alpha-yuva12](../research/qoi-next/alpha-yuva12/REPORT.md) · [round12-newdata](../research/qoi-next/round12-newdata/REPORT.md) · [stream12](../research/qoi-next/stream12/REPORT.md) · [QNC2两页规范](../research/qoi-next/qnc2-spec12/QNC2-spec.md)（PDF见 [QNC2-spec.pdf](../research/qoi-next/qnc2-spec12/QNC2-spec.pdf)）。

## 0. 结论摘要

- **798行简化版通过本轮独立复核，建议吸收为下一版正式C99整图参考**：头文件SHA-256 `D8D2A977…B84F0` 与用户 `review-rate11` 逐字节相同；原 `count_lines.py` 实测 **798/800计行（余2）**、脚本physical 852（实际851个换行+尾空元素）、模块 **29/66/270/303/130**；相对873减少75行，严格 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror`零警告。未删除Alpha、INDEX2、REF17、gap8或任何合法性校验。
- **旧873与798独立对拍未发现语义差异**：自建差分fuzz **2,525/2,525** 编码逐字节相同；独立手写合法位流 **2,432/2,432**（含非规范但合法码）旧/新解码raw与预测全等；负向/变异 **14,597断言0失败**，旧/新错误码/desc/输出全一致；内部位写/gap/grow **24,684检查**普通+ASan/UBSan全过；17个分配失败注入点一致；三主套件ASan/UBSan无报告。
- **全量实际互操作完成**：独立复核RGB24留出 **59/59**、RGBA b8 **119/119**、YUVA 0x15 **119/119**、round11新25的RGBA+YUVA **50/50布局行**、I420主表 **306/306全量非抽样**、新视频 **14/14**；旧873与新798编码流逐字节相同、分别解码回raw。c99ref12自身fresh summary同样 **failures=0**，I420 306分8片全量执行；跨旧/新实现1,153个案例三向通过。
- **证据等级须诚实**：RGBA/YUVA旧119与第十一轮25的实际 `.qnc2` 文件因上轮清理不在盘上；本轮从保留raw重建，流bytes/SHA256与已提交 comparison/r11记录逐项全等，再回环；不是直接打开旧流文件。RGB59读取实际旧流迁移对账；I420/视频从raw重建并与已发布payload位元数据/记录对账。
- **RGBA两处失败的根因不是颜色表仍不够大，而是整组语法与QOI逐像素RUN的结构差**：r11a10实际QOI1588→b6/b8/b10=1695/1672/1667B（+107/+84/+79）；r11a23 QOI701→797/798/798（+96/+97/+97）。b8净差+672bit/+776bit中，第二表+REF17词替换反而省1,508/158bit，但RUN/MASK分组成本+2,261/+1,015bit远超之；header/pad再回补−81bit。扩大表至1024不能解决。**建议保留b8+REF17，不继续扩大颜色表，不新增码字。**
- **YUVA r11a12失败主因是A平面，但不是“整条流由A主导”，也不足以支持二值Alpha专用码**：实际11496 vs QOY4 11026（+470B）；payload YUV10635.5B(92.63%)+A846.75B(7.37%)；失败增量中A成本比QOY实际alpha chunk多 **404.75B=净差86.1%**，YUV多73.5B，固定头尾−9B，补零+0.75B。144设计项中alpha_unique≤2共10项9胜1负（旧119 6/6胜，新25 3/4胜）；A平面实际0个gap8块。**不建议引入二值Alpha专码或落地packed/hybrid，YUVA暂不再加通用机制。**
- **真正独立自然/贴图小样本上两项候选均4/4胜**：严格来源族隔离后仅4项：真实秋叶照片抠图、带水珠黄玫瑰照片抠图、两张Qt随附天文环透明贴图（土星环/天王星环）。RGBA11 0x24实际1,456,066 vsQOI2,343,840 B，省887,774B（**37.8769%**）；YUVA11 0x15实际699,393 vsQOY4 887,706 B，省188,313B（**21.2134%**）。**自然照片抠图只有2项且仅132,500px；两张1024×512贴图占88.78%像素**，总百分比被其主导；无独立角色立绘、无自然场景/人物完整抠图、无陆地材质透明照片，不能外推总体。
- **C++14工程层原型已运行并把预算分工落到接口**：默认有界暂存encoder+单行原位decoder，显式workspace、分块输入、增量CRC、仅在成功finish后commit。单元 **2,594/0**；YUVA实际119全量：staged/replay编码各119/119，9种chunk×WholeRaw/RowSink两模式解码全过、负向全过；I420实际320编码staged/replay各320/320、整块feed两种decoder各320/320，**完整9chunk+负向只在30项分层子集跑全**；codec核心new/new[]计数全0；C99未改。
- **QNC2两页规范已形成并交叉审阅**：最终PDF/打印版实测 **A4两页**，含四正式profile全部解码规则、码字/位序表、可手工复算示例与错误分类；独立旧/新C实现解码示例全对。审阅发现并勘误三处旧FORMAT文字问题（不影响实际码流/代码）；规范明确只含当前RGB24/RGBA32/I420/YUVA420P，**原计划的YUV4:4:4/4:2:2仍未实现，未来扩展必须另行重算800预算**。

## 1. C99 798行简化版：吸收范围、实測等价与风险

### 1.1 行数与四项简化的语义

| 模块 | 873正式版 | 798简化版 | 变化 |
|---|---:|---:|---:|
| API | 29 | 29 | 0 |
| 位读写、CRC、缓冲 | 85 | 66 | −19 |
| RGB/RGBA | 320 | 270 | −50 |
| I420/YUVA | 308 | 303 | −5 |
| 容器与整图接口 | 131 | 130 | −1 |
| **合计（原脚本非空非纯注释）** | **873** | **798** | **−75** |

- 正式头 `c99ref12/qoi_next.h` 与用户实验头SHA逐字节相同；与c99ref11的补丁在旧873上应用后（LF规范化）完全复现798头。功能范围仍是唯一QNC2外壳与四正式layoutflags `0x00/0x01/0x24/0x15`；旧格式、b6/b10、packed/hybrid不在正式核心。
- **RGB/RGBA统一输出路径**：先读模式/长度再共用像素输出；GW线性逆变换残差直接在RGB域前缀累加，行首、上像素、prev、颜色表/两表/hint更新保持；MASK/RUN/COPY/RGB短尾的更新条件分别不变。独立静态审阅+手写流覆盖行首零GW等边界，未发现状态偏差。
- **统一位写入**：一个64位累加器写所有字段；当前公共路径非零字段最长40bit，进入最多7 padding bits，≤47<64；长一元零只增加待写位数不左移；帧尾补零共用；`qn_grow` 加倍前增加SIZE_MAX溢出保护。内部测试直接覆盖40k随机序列、255/300位零填充、have=0..7×边界及分配器逐点失败；旧/新输出一致。**风险注记**：`qn_put` 内部要求非零字段≤40bit；若未来新增非零字段≥64bit调用会触发未定义移位，当前公共API不可达。
- **gap8估长与输出共遍历**：`qn_gap(NULL,...)`只计位长，writer输出共用相同零段/gamma/非零遍历；I420路径不再计算gap8成本也不接受gap8。8,000组随机测长=实际输出=参考位长；动态覆盖证实I420 gap8相关9计数器全0、YUVA>0。

### 1.2 验证与实际流（独立复核）

| 测试 | 结果 | 说明 |
|---|---:|---|
| 原 count_lines / strict gcc C99 | 798/800、852 script-physical；0告警 | 旧873同口径；两版公共枚举/签名相同 |
| 差分fuzz（旧873 vs 798） | **2,525/0** | 2,408合成/边界+117 YUVA ROW RUN/gamma；编码逐字节、解码raw、header/desc一致 |
| 独立手写合法位流 | **2,432/0** | 独立Python构造/预测，非canonical；旧/新×(KEEP,native)全部解码raw=预测 |
| 负向/畸形/变异 | **14,597断言0失败** | 错误码/desc/输出一致；覆盖OK/ARG/MAGIC/LEGACY/FLAGS/GRAMMAR/LIMIT/DIMENSIONS/TRUNCATED/TRAILING/PADDING/CRC/BITS/PREFIX/RUN |
| 内部bit/gap/grow/分配失败/ASanUBSan | **24,684检查0失败**；17失败点一致 | 三主套件ASAN+UBSAN rc0、无报告/泄漏；未发现UB |
| 实际RGB24留出 | **59/59** | 实际旧QNRG流→QNC2迁移与旧/新重编逐字节；raw、legacy SHA/bytes/payloadbits对账 |
| RGBA b8 119 | **119/119** | 从raw重建流逐字节旧=新，SHA/bytes=已提交actual；两实现分别decode raw |
| YUVA 0x15 119 | **119/119** | 同上；总21,851,087B；raw SHA119、记录actual SHA/bytes119 |
| round11新25×两布局 | **50/50** | RGBA总501,126B、YUVA总427,760B；raw/actual SHA/bytes全对 |
| I420主306**全量** | **306/306** | 8片每行都跑新旧/参考；旧600,720,356→QNC2 600,714,542B；两实现decode各306/306 |
| 新视频14 | **14/14** | 旧18,207,831→QNC2 18,207,565B；payloadbits14/14 |

c99ref12自身fresh `results/summary.json`：**failures=0**；合成470/470、调色板6/6、gap8专项10/10、负向全过、RGB59、RGBA119、YUVA119、新25 RGBA/YUVA各25、I420306全量分片、视频14；跨873共1,153案例三向一致。测试日志最初出现119条`yuva ref stats vs csv` FAIL，经双方定位是**测试夹具键名误配**：CSV列`legacy_left_blocks/legacy_up_blocks`而工具`--stats`实际键为`left_blocks/up_blocks`；数值逐项一致。修映射后fresh全过，非码流/解码差异；`harness_initial_statsbug.log`与`merge_provenance.json`保留。

证据限制：RGBA/YUVA旧119及round11新25的实际流文件未在磁盘，独立复核采用raw重新编码并与tracked实际SHA/bytes全等，不能发现记录本身错误（记录同时与review汇总一致）；旧873与798同代码谱系，另有独立Python位流构造/期望/负向及旧C++参考证据补强，但未从零重写第三套C参考。未测性能/指令数/吞吐；未实现4:4:4/4:2:2/NV12/packed/hybrid；本次等價验证不把798当产品冻结。

## 2. Alpha 失败项逐块诊断（只分析，不新增机制）

### 2.1 RGBA b8 两个失败：WORD替换在省，GROUP/MASK结构在超

所有数为实际完整流/独立Python位账本，并复跑冻结`rgba11_tool`重建；模型对b6/b8/b10/base与QOI共12条流逐字节一致。

| 项 | QOI B | RGBA11 b6 / b8 / b10 | b8 Δ | b8总比特桥（QOI→cand） |
|---|---:|---:|---:|---|
| r11a10（80×80,K=210） | 1588 | 1695 / **1672** / 1667 | +107/+84/+79 B | 12,704→13,376（+672bit=84B）：payload 12,528−1,508+2,261=13,281，固定头/补零−81 |
| r11a23（96×96,K=29） | 701 | 797 / **798** / 798 | +96/+97/+97 B | 5,608→6,384（+776bit=97B）：payload 5,432−158+1,015=6,289，固定头/补零−81 |

b8分组成本精确拆分（bits）：

| 项 | RUN模式净超QOI RUN份额 | MASK改变侧组头(prefix3+mask_on) | MASK重复mask0超QOI RUN份额 | GW8 | COPY_UP | 分组总超额 |
|---|---:|---:|---:|---:|---:|---:|
| r11a10 | +720.883 | +1,123 | +453.245 | −27.128 | −9 | **+2,261** |
| r11a23 | +1,054.969 | +468 | +283.569 | +4.097 | −795.635 | **+1,015** |

- **词替换实际是省**：r11a10 REF17保留32个、INDEX2等共省1,508bit（REF17保留736；INDEX2替代REF17/RGB/RGBA/LUMA合计772）；r11a23省158bit。所以并非17bit/第二表literal更贵，而是整组/MASK/RUN代价把收益抵消。
- **RUN覆盖差**：QOI RUN为8bit码覆盖1..62个连续重复像素；候选整组10bit码只覆盖完整8像素组且行尾强制flush。r11a10重复5779px：QOI179码/1432bit；候选612组覆盖4896px/175码/1750bit，**丢883重复**（MASK0 835、GW8 41、COPY_UP 7）。r11a23重复8893px：QOI250码/2000bit；候选957组覆盖7656px/262码/2620bit，**丢1237**（MASK0 467、GW8 7、COPY_UP 763）。
- **行边界**：两项宽80/96都能被8整除，tail=0，线性8组集合与候选RUN组集合完全相同，边界覆盖损失0；但RUN码不能跨行，额外46/95个码=460/950bit（占净差68.45%/122.42%）。即使仅作诊断去掉跨行限制，RUN模式本身仍净超260.883/104.969bit。
- **第二表/原64槽**：r11a10第二表命中388次，其中357次(92.0%)旧8bit已胜，仅31 eligible，实际流写INDEX2 27次（4个位于GW8/COPY_UP内部而未落码）；r11a23命中295次、294次旧8bit已胜，**仅1个eligible且实际只1次**（仅4像素冷门色）；b10零桶冲突仍仅1 eligible，b6→b8→b10令其payload 6287→6289→6291bit、字节797→798→798，说明r11a23 b6反而最小。r11a10旧64槽190个changed重写像素占QOI words6080bit，31个eligible来自冲突miss；两图REF17分别最终32个/6个省736/138bit量级。
- **不足8组重复落在MASK**：MASK重复mask0与大组头超逐像素基线部分：r11a10 +453.245+1123，r11a23 +283.569+468；整组pick词省不能抵消。若保留候选picks、仅把重复改按QOI逐像素RUN计费的理论payload=11,020/5,274bit，比实际省2,261/1,015bit（282.625/126.875B）——**仅诊断假设，不是新格式或已实现收益**。单块最大正差仅+10.778/+10.613bit，top10正差块占15.79%/13.26%，不是单点异常而是多块同类超额累积。
- 结论：修复方向若未来考虑，应针对“组内短重复/行边界可表达性/MASK额外结构”的整组语法成本，而非继续扩大第二表；本轮不设计/不实现新码字，不把这两项或诊断假设外推到全体。

### 2.2 YUVA全部14项：r11a12的A成本与其余13项不是同一主因

全部14条候选0x15实际流从raw重编，bytes/stream SHA匹配记录；QOY4/QOY3用未改`third_party/qoy.h`实际编码。QOY4−QOY3为边际，含A改变对颜色RUN的联合影响，不能直接当纯A成本。

**r11a12（152×180,K255 RGBA、仅两种A、透明47.13%，候选11496 vs QOY4 11026，Δ+470B）**：

| 项 | 候选实际bits/bytes | QOY对照 | 差额 |
|---|---:|---:|---:|
| YUV（Y62403+U12127+V10554） | 85,084bits=10,635.5B | QOY3总10,584B；去22B固定头尾后非A部分10,562B | 非固定项+73.5B |
| A全分辨率平面 | 6,774bits=846.75B（占payload 7.37%） | QOY实际alpha chunk 442B（A18×58+A42×163） | **+404.75B，占净Δ86.1%** |
| QOY4−QOY3边际 | — | 442B（joint=0） | 恰等于QOY alpha chunk |
| QNC2固定头尾/补零 | — | — | 固定头尾−9B，补零+0.75B；合计+470.0B闭合 |

r11a12 A平面实际 **0个gap8块**（全legacy GH/UP/zero-RUN及整行REPEAT_RUN）；边界alpha变化982px、16×16混合满块335/1620、短尾10/180、2×2跨alpha边163/6840。仅凭“二值Alpha”不能断言需要专用码：144设计项中alpha_unique≤2共10项9胜1负（旧1196/6；新25四项3胜1负，唯负r11a12；严格恰好2值8项7胜1负）。**不建议新增二值A码，不实现packed/hybrid。**

**其余13项（旧13实际）要点**：14项失败均保留；r10u07是极端稀疏A案例：候选6285 vsQOY4 5992 Δ293，QOY3仅98B，QOY边际5894B中alpha chunk3652B+joint2242B；候选A=50,086bit=6,260.75B，占payload99.8226%，相对边际只多366.75B，但相对QOY真实alpha chunk多2608.75B。说明单看QOY边际会误判。分组上旧45大图Δ合计+10601B，其中YUV项+12057.875B、A项净−1431.125B（syn大图A回补）；旧45小图Δ+103B主要A+118.875；第十轮小图8项Δ+3119B中A+2107.625、YUV+1095.5（5/8 A项更大）。总体旧大图多为YUV主导，小图/新小图多为A相对边际超额；不是单一机制。完整14项字节/平面/块/行表见 [alpha-yuva12/REPORT.md](../research/qoi-next/alpha-yuva12/REPORT.md) §3。

## 3. 新独立自然照片抠图与天文透明贴图（4项）

在旧144设计项之外按预注册规则盘点本地公开/软件随附素材，未联网、未读私人目录。头部筛查180,445图/162,531 PNG/103,245 alpha-capable，Pillow全核验15,494尺寸合格alpha变化记录（去重5,067唯一源SHA）；绝大多数为软件UI/图标/文档/渲染；自然照片多数无alpha或alpha恒255。语义合格资产仅9个，按同目录/同族归一，每族仅取预注册源SHA最小1项，得4项/4独立族；另5个同族备选（同组其他秋叶、小黄鸭、地球云图等）排除不入主表。旧144的来源SHA/路径/父目录/历史raw SHA均零交集；16raw SHA复读全对；透明区隐藏RGB完整保留（alpha=0的489,442px中379,388 px隐藏RGB非零，四项源隐藏RGB SHA均保持）。

| 匿名ID | 类别/来源属性 | 尺寸、颜色基数 | QOI RGBA实际 | RGBA11 0x24实际 | 节省 | QOY4实际 | YUVA11 0x15实际 | 节省 |
|---|---|---|---:|---:|---:|---:|---:|---:|
| r12n00 | natural_cutout；真实秋叶照片透明抠图（Qt随附） | 110×110,K=6310 | 27,386 | 21,686 | −5,700（20.8136%） | 11,849 | 11,399 | −450（3.7978%） |
| r12n01 | natural_cutout；带水珠黄玫瑰真实照片抠图（Qt随附） | 400×301,K=49469 | 219,724 | 125,203 | −94,521（43.0181%） | 84,442 | 60,045 | −24,397（28.8920%） |
| r12n02 | texture_material；土星环透明天文贴图（Qt3D随附，Solar System Scope CC-BY-4.0） | 1024×512,K=48826 | 1,231,682 | 658,561 | −573,121（46.5316%） | 461,000 | 352,615 | −108,385（23.5108%） |
| r12n03 | texture_material；天王星环透明天文贴图（Qt3D随附，NASA/JPL PIA00033） | 1024×512,K=69100 | 865,048 | 650,616 | −214,432（24.7885%） | 330,415 | 275,334 | −55,081（16.6702%） |
| **合计** | 4项4独立族、1,181,076px | — | **2,343,840** | **1,456,066** | **−887,774（37.8769%），4/0/0** | **887,706** | **699,393** | **−188,313（21.2134%），4/0/0** |

按类别：natural_cutout 2项/132,500px，RGBA省40.5572%、YUVA省25.8041%（各2胜）；texture_material 2项/1,048,576px，RGBA省37.5610%、YUVA省20.6549%（各2胜）。全部实际流经review-rate11的**798行简化C99 CLI**，RGBA flags0x24、YUVA0x15全对，上下游回环4/4；没有用旧SHA代替实际流。

边界：这是4项小样本、非随机非盲；两张贴图占像素88.78%，总节省率被主导；自然照片抠图仅2项且110×110、400×301。没有找到独立原创角色立绘、没有自然场景/人物完整背景抠图、没有陆地材质透明照片；不能外推“自然透明总体更优”，不能据此冻结Alpha载荷。来源许可/署名由报告保留，tracked只匿名ID/族标签/源SHA，不写本地路径。

## 4. C++14工程层：固定历史、显式workspace、流式输入与CRC提交

按用户定义，C99只承担整图参考与全部解码规则；C++14 `stream12` 是独立工程原型（未集成正式库，不改C99）。范围仅最终平面I420 flags7(0x01)与YUVA 0x15(ROW RUN+gap8)，不扩展RGBA/RGB流式、不新增packed/hybrid。

- **Encoder（默认有界暂存）**：`RowEncoder`逐行借用调用方稳定当前行，外部样本严格单读（真实全量externalReads==raw_bytes）；固定历史65,536B；staged=true前缀暂存容量4,608B，真实流峰值YUVA48B/I420全部编码最高229B，w65536对抗36,855bit/4,607B；staged=false历史重放对照不需prefixStage，输出与staged逐字节相同。增量写QNC2头/载荷/CRC尾，无待输出整行67,584B暂存。
- **Decoder（单行原位）**：两种输出模式：`DecodeWholeRaw`直接写调用方整幅raw、decoder自有history=0；`DecodeRowSink`用调用方单行scratch+固定65,536B history、行回调暂定交付。UP先读旧x、LEFT读新x−1、COPY_ROW/REPEAT_RUN复制上一行、CONST_RUN填行。输入逐字节feed，可在gamma、短尾、gap8 body、平面边界任意chunk切分；未完成token回滚到bit偏移，不写半块。
- **显式workspace/对齐**：由`EncodePlan/DecodePlan`计算偏移容量，可单块carve或分列。本轮x86-64 GCC16.2.1实测：`sizeof(RowEncoder)=456B/align8`、`sizeof(StreamDecoder)=408B/align8`；EncodePlan(YUVA,w65536,h64,outputStage4096) staged=**74,696B**（含state456+history65536+stage4608+outputStage4096），无outputStage=70,600B；replay无outputStage=65,992B。DecodePlan WholeRaw=**1,432B**（state408+scratch1024），RowSink(maxW65536)=**132,504B**（含调用方输出行65536及独立history65536）。这些是显式总workspace，不再把4,635B阶段状态说成总内存；输出缓冲/caller raw另列。
- **无隐藏堆**：codec调用区间覆写全局operator new计数，所有单元/实际YUV/I420运行new/new[] **0次0B**；核心无malloc/vector/string/异常，仅workspace attach用placement new。核心对象仅保存状态，历史/stage/output均由调用方附件提供。
- **增量CRC与最终提交**：CRC32精确覆盖`[0,total-4)`逐字节一次；顺序trailing→padding→CRC；feed过程中从不commit；任一分块/截断/尾随/CRC/padding/容量/语法错误都粘滞失败且不commit、不越界；CRC失败时调用方raw甚至行回调可能已全部tentative写入但仍committed=false，只有`finish()`在全输入结束且长度/补零/CRC/语法全有效后返回OK才committed=true。此语义与用户接受的“允许暂存/暂定输出、CRC成功后提交”一致。

实际验证结果：

| 测试 | 结果 | 备注 |
|---|---:|---|
| 单元/合成 | **2,594 checks/0** | workspace、staged/replay roundtrip648、decoder chunks1080、RowSink216、stage边界24、负向、tentative/sticky、容量、header/grammar等 |
| YUVA 0x15实际119 | **119/119全量** | staged与replay各119编码逐字节等于只读yuva11重编参考；参考SHA/bytes/bits119/119=记录actual；WholeRaw+RowSink×9chunk（whole,1,2,3,7,64,random×2,boundary）×119=2,142次解码全过；2849 checks/0 |
| YUVA负向/容量 | 全量119 | 4CRC尾字节翻转、2尾随、3截断、padding适用104、容量、relabel0x0D117拒+2纯常量合法；全未commit、guard完整 |
| I4200x01实际320（306+14） | 编码**320/320**；整块feed解码**320/320** WholeRaw+RowSink | staged与replay各320/320逐字节等于只读c99ref11参考；参考总618,922,107B；核心new0、external=raw |
| I420全量chunk/负向 | **仅30/30分层子集**（14视频+16review按大小），非320全量 | 9chunk×2模式+负向+容量740 checks/0；所有320只跑整块feed两模式，两种性质区分清楚 |
| 0x0D可选对照 | 编码staged/replay119/119 | 未跑0x0D/0x05完整decoder suite |

限制：仅平面I420/YUVA；RGB/RGBA流式返回ERR_UNSUPPORTED；4:4:4/4:2:2未实现；未测吞吐/性能/RSS；I420全量分块未全跑；未集成C99或正式库。固定内存约束继续保留，由工程层显式workspace承担。

## 5. QNC2两页规范、文档勘误与范围缺口

`research/qoi-next/qnc2-spec12/` 交付[QNC2-spec.md](../research/qoi-next/qnc2-spec12/QNC2-spec.md)、打印HTML/PDF、[WORKED_EXAMPLES.md](../research/qoi-next/qnc2-spec12/WORKED_EXAMPLES.md)、[SELF_AUDIT.md](../research/qoi-next/qnc2-spec12/SELF_AUDIT.md)、示例生成/交叉检查脚本和REPORT。最终PDF实测 **A4两页**（pypdf及/Pages计数均2；正文采用紧凑技术排版7.2pt/行高1.10/边距6–7mm），长示例走查放附录；未为页数删解码规则。正文覆盖QNC2容器、四正式profile、状态/码字/位域、ROW RUN/gap8、合法性/错误和最小手算示例；verify12用旧873与新798两个独立C驱动解码其A–E及额外W=15短尾gap8向量全部raw全等，重编码逐字节等于所列hex；`check_examples.py`7正例+负向、`crosscheck_ref.py`392随机小流+5行捷径全过。

规范审阅发现并在新规范中修正/旧FORMAT加勘误的三处文字问题（均不改变代码、实际流SHA/字节或估算）：

1. `c99ref11/FORMAT.md` §2 RGB颜色槽哈希漏写默认A=255的`11·255=53`；正确为`(3R+5G+7B+53)&63`。c99ref12/FORMAT已正确，旧c99ref11/FORMAT已加勘误。
2. `rgba11/FORMAT.md` §8 v3示例raw第二像素写成`00 00 00 65`，但所列18B/49bit流实际对应`00 00 00 41`（A=0x41）；用0x65得到17B/45bit且INDEX2不命中。已把旧示例改为0x41并注勘误；代码/流正确。
3. `yuva11/FORMAT.md` §3.2“gap8对短尾不可能更短”错误。反例W=15,H=1,Y=[0×14,128],U/V/A=0：GH tag14需30bit，gap8只需10+gamma(15)7+8=25bit；`qnref`实际输出19B流`514e4332150f01fec3ff0f70800304407fdd7c`（p=59）且独立解码复原。旧FORMAT已改注；当前编码器实际选择与规范一致。

规范明确当前只含RGB24/RGBA32/I420/YUVA420P；**原计划设计范围的YUV4:4:4/4:2:2及带alpha的其他采样几何仍未实现、未验证、未纳入798行核算**。现有800预算只对当前四布局通过，未来加入4:4:4/4:2:2必须重新核算规范与C99预算，不能把当前798说成完整原定格式范围。Alpha载荷暂不冻结，QNC2外壳稳定是候选方向，是否正式冻结待用户决定。

## 6. 判定与下一轮建议

1. **采用c99ref12/798作为下一版正式C99参考候选**：语义、全量实际互操作、预算均通过独立复核；保留c99ref11/873为历史审计基线。不要将旧实现直接覆盖；待用户确认后可把798提升为正式并更新主文档。暂不增加新解码操作码，眼下仅余2行预算。
2. **接口分层照用户意见固化**：C99=整图内存参考实现/完整编解码校验/四布局/800预算；C++14工程层=`stream12`方向的有界暂存encoder、单行原位decoder、显式workspace、流式/增量CRC/最终commit，单独计复杂度，不挤进800。下一步补I420全量chunk/负向与更多边界、再集成正式库及性能测量；目前原型范围只平面I420/YUVA，未测性能。
3. **RGBA：保留b8+REF17，不再扩大颜色表**。两失败由整组RUN/MASK结构造成，词替换已省；若未来再动语法，应以这两图的逐块可加证据探索“短重复的组内表达”而非增加颜色表/更多通用码字；当前不新增码字、不冻结Alpha载荷。
4. **YUVA：暂停增加通用机制**。gap8已有价值但仍有14失败；r11a12是A平面cost对QOY alpha chunk过高而非整体A主导，二值A在同集9/10胜，不足以设计专用码。packed/hybrid暂不落地。后续如继续，应以真实独立自然透明/立绘/贴图新留出复验，且逐流公布失败。
5. **真正新素材仍稀缺**：本轮4项（2自然抠图+2天文贴图）全部实际胜，但样本太小且被大贴图加权；仍缺独立角色立绘、自然场景/人物透明抠图和陆地材质贴图。下一轮应先向用户/外部合法素材库索取更多独立家族，预注册后按来源家族隔离验收，不用旧集或合成图凑数。
6. **QNC2两页规范可进入候选冻结审阅**：需用户审阅/确认Alpha载荷是否冻结后再称正式规范；保留4:4:4/4:2:2缺口声明。SIMD/CUDA继续暂缓；当前未测798简化版速度代价，不应宣称性能提升或无回退。

## 7. 产物与清理

本轮新增 `research/qoi-next/{c99ref12,round12-verify,alpha-rgba12,alpha-yuva12,round12-newdata,stream12,qnc2-spec12}/` 及本报告、README/PLAN索引；旧FORMAT三处勘误已在旧文件标注。raw/实际流/编译物只在ignored build，用户恢复的round11 raw与旧data/review保留；第十一轮临时构建/进度草稿/缓存已清理，可由各目录脚本重建。实际RGBA/YUVA119及r11新25流文件未在盘上，本轮按保留raw重建并匹配已提交SHA/字节，报告与本轮独立证据中均明确区分。未执行git commit，变更以最终暂存区为准。
