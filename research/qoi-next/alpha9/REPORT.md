# QOI Next 第九轮 alpha9：RGBA32 / YUVA420P 四通道真实 alpha 无损码流与上游实际流对照

共享任务 **task-45**；Timeline `tree-7174d07c5379306a`，`tasks=alpha9`。工作目录 `E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`）。写入仅 `research/qoi-next/alpha9/` 与 `bin/qoi-next-research/build-alpha9/`；未修改 `research/qoi-next/alpha/`、`corpus/`、`rgb8/`、`yuv8/`、`prototype/`、`third_party/` 等分配外目录；未执行 git add/commit/stage。原始数据/码流/编译物只在 ignored `bin/` 下；新透明素材使用匿名 ID；系统/用户源 PNG 不复制进 tracked 路径。

## 0. 结论摘要

- **交付**：完整、可实际编码→解码的 **QNA9 v1** 实验双布局码流：[qn_rgba9.hpp](qn_rgba9.hpp)（layout 0 = RGBA32，8 像素组四模式）与 [qn_yuva9.hpp](qn_yuva9.hpp)（layout 1 = YUVA420P，Y/U/V/A 四平面，A 全分辨率直通不子采样）；20 B 头 + LSB-first 载荷 + 12 B 尾，固定 32 B 开销全部计入实际字节与 bpp。[FORMAT.md](FORMAT.md) 给出 bit-exact 语法、alpha 标志/扫描顺序、模式/版本区分、错误码与 container9 映射；已同步 container9 草案（base layout + flags bit0=ALPHA；A 在 V 后全分辨率逐行）与 c99ref（含最后一次短尾语法修订）。
- **上游是真实完整码流**：QOI RGBA32 用未改的原版 `third_party/qoi.h` channels=4（含 14 B 头 + 8 B 尾），QOY 四通道用未改的原版 `third_party/qoy.h` channels=4 YCbCr420A（经 `benchmark/qoy_ref.c` + `benchmark/qoypp_bench_image` 构造同一 Y/U/V/A 样本的 10 B 块，含 QOY 头尾）。**45 项 × 4 条主码流（候选 RGBA、候选 YUVA、QOI RGBA、QOY4）全部编码/解码逐字节往返 exact**；另 QOI RGB-only（去 alpha 对照）45/45 往返 exact；QOY3（去 A 对照）只编码计字节。QOY4 总计与 round8-holdout 独立算出的 11,618,036 B 完全一致；round9 27 项 QOI/QOY4 的逐项字节与流 SHA-256 与 newdata 的 `alpha_upstream.csv` 54/54 完全一致；旧 15 项 QOI 2,792,912 B 15/15 逐项等于第五轮记录，QOY4 1,291,191 B、QOY3 817,402 B 总计与 qoy4-bench/第五轮 baseline 一致。
- **总字节（45 项，46,097,120 px，全部计入 32/22 B 头尾）**：
  - **RGBA32：候选 30,924,155 B（5.3668 bpp）vs QOI RGBA32 41,229,854 B（7.1553 bpp）→ −10,305,699 B / −25.00%（0.7500×）**；每流严格小于 38/45，等于 0，大于 7。候选含 alpha 仍比 QOI RGB-only（31,715,771 B，5.5042 bpp）小 791,616 B（−2.50%）。
  - **YUVA420P：候选 14,958,975 B（2.5961 bpp）vs QOY4 19,733,097 B（3.4246 bpp）→ −4,774,122 B / −24.19%（0.7581×）**；每流严格小于 16/45，等于 0，大于 29。候选含 alpha 仍比 QOY3（同一 YUV、无 A：15,578,710 B，2.7036 bpp）小 619,735 B（−3.98%）。
  - 分数据集：legacy15 RGBA −42.17% / YUVA −15.83%；round8 真实变化 alpha RGBA −16.52% / YUVA −32.18%；round9 新真实透明集 RGBA −27.40% / YUVA −20.43%。
- **硬约束没有过（如实）**：按“每一流严格小于上游”，**RGBA 输 7/45**：`real_icon_ignore`（3273 vs 2903，+370，1.127×）、`real_icon_ribbon`（8943 vs 8370，+573，1.068×）、`real_icon_family`（10507 vs 8937，+1570，1.176×）、`r9a08`（989 vs 987，+2 B）、`r9a10`（894 vs 893，+1 B）、`r9a13`（8137 vs 7571，+566）、`r9a14`（3437 vs 3085，+352）。**YUVA 输 29/45**：旧 15 项中 12 项（除 splash/ramp/radial 外全输图标/文字/精灵/平坦）、round8 0/3 输（3/3 胜）、round9 17/27 输（8 个 30×30 小精灵 0/8 胜、1 个 logo 0/1、7 个 sysres 0/7、`r9a25` 206,364 vs 201,684）。**因此不能宣称全面/逐流优于 QOI 或 QOY；总字节优势由大幅胜出的大图（round9 艺术 4 项、sysapps 6/7、round8 游戏、legacy ramp/radial）驱动。** 未挑图、未排除透明内容、未对失败流事后挑选模式。
- **alpha 增量与来源**：45 项 = **38 真实 + 7 合成**；43 项 alpha 变化、2 项常量（legacy `syn_flat_transparent` A=0、`syn_flat_semitransparent` A=128）；像素加权 40.3% A=0、20.6% A=255、39.2% 部分透明。同一样本的上游 alpha 增量：**QOI RGBA − QOI RGB-only = 9,514,083 B（1.6511 bpp）**；**QOY4 − QOY3 = 4,154,387 B（0.7210 bpp）**。候选 YUVA 的 A 平面精确 payload = **2,885,928 B（0.5008 bpp，为 QOY alphaΔ 的 0.695×）**；候选 YUV 部分 = 12,071,586 B（2.0950 bpp，为 QOY3 的 0.775×）。两个分量在**总量**上都小于上游；YUVA 输的流主要是小图标/小精灵，见 §5。
- **设计要点**：RGBA32 用 8 像素组 `GW8_4`（(R-G,G,B-G,A) 域、四通道 ZigZag/宽度码）/长 RUN / `MASK`+QOI RGBA 像素码字（INDEX/DIFF/LUMA/RGB/RGBA，color[64] 零初始化、prev=(0,0,0,255)）/COPY_UP；短尾改为“1 bit same + QOI RGBA 码字”（比初版 raw 32 bit/px 大幅改善窄宽/稀疏透明：round9 RGBA 胜场 15→23，r9a18 4081→593 B，现小于 QOI 691 B）。YUVA420P 用 Y/U/V/A 四平面 GH16 固定宽/Rice + 行内零 RUN + 块级 LEFT/UP + 每行 1 bit COPY_ROW；A 独立全分辨率行状态。无 QOI/QOY 回退模式、无帧级选择器；仅标量、单遍追加、固定行缓冲（YUVA）+ 固定 64 KiB payload 缓冲。
- **可用性判断**：作为**实验性 alpha 专用块码流**可用且正确，RGBA32 对大艺术图/系统 UI 大图/游戏截图/连续 alpha 有显著收益；但对稀疏小图标、小精灵（尤其 YUVA）仍输上游。**不建议直接作为 QOI/QOY 的通用替代或在未加逐帧模式选择/更强小图 alpha 编码前定稿。** 若需要每流不败，应显式加入帧级上游回退/混合选择（本轮未实现、未测，不能拿未测选择器当结论），或改进 YUVA 小尾/小图标 alpha 编码后再验证。

## 1. 透明语料盘点、重建与来源

### 1.1 旧 round3 alpha 语料（旧 raw 已被清理）

`bin/qoi-next-research/data/round3` 已不在（现只有 round6/7/8/9）。但 `research/qoi-next/corpus/build_corpus.py` 的源路径仍可访问，我用未改的 corpus 源程序与 `fixtures.py` 在 ignored `bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/` 下逐项**重建**了旧 15 个 alpha 项：
- 8 个真实 Windows 系统透明 PNG（原位读取，不复制到 tracked）：`real_icon_answer`(96×96, Answer.scale-400.png)、`real_icon_ignore`(96×96, Ignore.scale-400.png)、`real_icon_ribbon`(256×256, RibbonToast.scale-400.png)、`real_icon_family`(256×256, MicrosoftFamily.scale-400.png)、`real_icon_tinytile`(284×284, TinyTile.scale-400.png)、`real_icon_splash`(2480×1200, splashscreen.scale-400.png)、`real_icon_icecream`(1080×1080, ErrorPageIceCreamCone.png)、`real_ui_card_paused`(414×260, PausedCapture.png)；
- 7 个确定性合成 RGBA（corpus/fixtures.py）：`syn_text_strip_aa`(1536×384)、`syn_alpha_ramp`(1024×512)、`syn_alpha_radial`(768×768)、`syn_sprite_flat`(512×512)、`syn_icon_antialiased`(512×512)、`syn_flat_transparent`(256×256, A=0)、`syn_flat_semitransparent`(256×256, A=128)。

重建脚本：[rebuild_alpha_corpus.py](rebuild_alpha_corpus.py)。结果在 `E:/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/build-alpha9/round3_alpha_rebuild/manifest.json`（ignored）。**与第五轮 `research/qoi-next/alpha/items_alpha.tsv` 对账：alpha 统计（0%/255%/部分%/unique/mean_abs_dh/dv）15/15 全匹配、0 mismatch；用当前 QOI 编码得到的旧 15 项 RGBA 字节 15/15 等于旧记录的 `qoi_rgba_bytes`（合计 2,792,912 B）**；QOY4 合计 1,291,191 B、QOY3 合计 817,402 B 也分别与 qoy4-bench 与第五轮 baseline 完全一致。因此这批重建与旧语料是字节级同源（源 PNG/合成算法未变）。

### 1.2 round8 的真实变化 alpha 项（3 项）

round8 manifest 中 `alpha_varying=true` 的 3 项（其余 screen/window 的 alpha 恒 255，不用于变化 alpha 结论）：

| id | 来源 | 尺寸 | alpha 范围/unique | A=0% / A=255% / 部分% |
|---|---|---|---|---|
| r8win00 | round8 CUA HYP 窗口 PNG（r8_00_HYP_264440.png；真 CUA 截图） | 1282×721 | 8..255 / 95 | 0.00 / 99.56 / 0.44 |
| r8game09 | OneDrive 游戏截图 PNG（round8 game2 源） | 3840×1824 | 0..255 / 256 | 0.51 / 36.00 / 63.50 |
| r8game11 | OneDrive 游戏截图 PNG（round8 game2 源） | 3541×1698 | 0..255 / 256 | 0.03 / 35.84 / 64.13 |

`r8win00` 只有 4,074/924,322 像素非全不透明（alpha 8..255），是真实窗口的轻微透明；两个游戏截图约 64% 像素为半透明，是真实大图变化 alpha。RGBA 从原 PNG 的 straight RGBA 读取；YUVA = round8 `i420.raw`（该集是扁平化 RGB24 转 I420）的 Y/U/V + 原 A 平面（与 legacy YUVA 构造一致）。源 PNG 不复制，派生 raw 在 ignored `build-alpha9/round8_alpha/`。

### 1.3 round9 新独立透明留出集（27 项，全部真实）

由 round8-holdout（task-48）构建：[alpha9_manifest.json](<E:/Git/qoipp/.agents/worktrees/feat-qoi-next/bin/qoi-next-research/data/round9/alpha9_manifest.json>)（ignored）、raw 在 `bin/qoi-next-research/data/round9/alpha/r9a00..r9a26/`（`rgba32.raw`、`i420.raw`、`yuva420p.raw` 等）、上游基线 `results/alpha_upstream.csv`。27 项**全部真实透明 PNG、27/27 alpha 变化且 alpha_min<255、无合成**，总 25,316,524 px：4 个新艺术插画 1152×2048（A unique 255，zero 37–57%，partial 43–63%）、8 个 30×30 小精灵、1 个 190×38 logo、7 个 50–256 新 SystemResources 图标（A unique 4–23）、7 个 1536²/2480×1200/1208×1224/1224×966 新 SystemApps（A unique 163–256、partial 1.3–95.7%）。按 round8-holdout 的校验：源文件 SHA 与旧集无交集、raw SHA 无交集、来源目录未在旧集出现。YUVA 的 Y/U/V 来自 straight RGB 的 BT.601 I420（与 `i420.raw` 前缀相同），A 全分辨率附 V 后；RGBA32 为 straight 交错。

### 1.4 三集合并与 alpha 变化来源

| 数据集 | 项数 | 像素 | 真实/合成 | alpha 变化/常量 | 加权 A=0% / 255% / 部分% | RGBA 来源 | YUVA YUV 来源 |
|---|---:|---:|---|---:|---|---|---|
| legacy15 | 15 | 6,839,496 | 8 / 7 | 13 / 2 | 64.8 / 15.6 / 19.6 | 系统 PNG 原位读 + 合成 fixtures | 扁平化 RGB24 的 I420（历史 corpus 约定）+ A |
| round8_alpha | 3 | 13,941,100 | 3 / 0 | 3 / 0 | 0.3 / 40.1 / 59.6 | 3 个真实源 PNG straight RGBA | round8 扁平化 I420 + A |
| round9_holdout | 27 | 25,316,524 | 27 / 0 | 27 / 0 | 55.7 / 11.1 / 33.2 | 27 个真实透明 PNG straight RGBA | straight RGB 的 I420 + A（与 i420 前缀同） |
| **合计** | **45** | **46,097,120** | **38 / 7** | **43 / 2** | **40.3 / 20.6 / 39.2** | | |

说明：legacy 与 round8 的 YUVA YUV 用扁平化 RGB（alpha 合成到背景 RGB(32,36,43)）转 I420，与旧 qoy4-bench/round5 基线同口径；round9 新集按 round8-holdout 约定用 straight RGB 转 I420。该差异只影响 YUV 内容，**不影响 A 平面/alpha 统计**；跨集 bpp 不能直接横向比较 YUV 绝对量，但每集内部候选与上游用同一 raw，对照公平。两常量 alpha 项仍保留在统计里（没有排除）。

## 2. 上游实际码流基线（不是估算/诊断）

- **QOI RGBA32**：`third_party/qoi.h` 原版 `qoi_encode(data, desc{channels=4,colorspace=0}, &len)`，返回完整码流（magic `qoif` 14 B 头 + QOI 字节 + 8 B 尾 `00..01`）；`qoi_decode(...,0)` 得 4 通道并逐字节等于输入 raw（45/45 exact）。旧 15 项字节逐项等于第五轮记录；合计 2,792,912 B。也计算 **QOI RGB-only 对照**：同一 rgba32 的 R,G,B 三通道（alpha 丢弃、内容不变）用 channels=3 完整流并做 45/45 往返 exact；用于 alpha 增量。
- **QOY 四通道 YUVA420P**：`third_party/qoy.h` 原版 channels=4 `QOY_FORMAT_YCBCR420A`。把同一 `yuva420p.raw` 拆成 planar(Y,U,V,A)，用 `qoypp_bench::make_reference_blocks(planar,true)` 生成 10 B/2×2 块（该块布局是 qoy.h 的原生 YCbCrA 输入），`qoy_ref_encode_blocks(blocks,W,H,4,0)` 返回完整 QOY 流（14 B 头 + 块码 + 8×0xFF 尾），再 `qoy_ref_decode_blocks(stream,len,4)` 回块并与输入块逐字节比较（45/45 exact）。**QOY4 合计 19,733,097 B；round9 27 项 11,618,036 B 与 round8-holdout 结果完全一致；legacy 15 项 1,291,191 B 与 qoy4-bench 一致**。
- **QOY3 对照**：同一 YUV、无 A：`make_reference_blocks(planar,false)`（6 B/块）→ `qoy_ref_encode_blocks(blocks,W,H,3,0)`；仅编码计字节用于 alpha 增量（未做 QOY3 解码回环，明确标注）。合计 15,578,710 B；legacy 合计 817,402 B 与第五轮 baseline 一致。
- **上游头尾全部计入**：QOI 最少 22 B（14+8）、QOY 最少 22 B（14+8）；QNA9 固定 32 B（20+12）。小图上候选多 10 B 固定开销是实际成本，已在逐项字节/判定中体现，没有剔除或折算。
- **独立核对**：[verify_artifacts.py](verify_artifacts.py) 用 Python hashlib/zlib 重算 dump 的 270 个流 SHA 与 CSV 全等（270/270）、逐流长度/头尾/CRC 检查通过（QNA9 90/90、QOI 45/45、QOY4 45/45；另 QOI3/QOY3 各 45 的 SHA 也匹配）；结果 [results/artifact_sha_check.json](results/artifact_sha_check.json)。

## 3. QNA9 v1 实现（语法全文见 FORMAT.md）

- 容器：`QNA9` magic、version 1、20 B 头（layout 0=RGBA32/1=YUVA420P、flags=0x01 ALPHA、W/H、header CRC32）+ LSB-first payload + 12 B 尾（payload_bits u64、payload CRC32）；无尾随字节；严格单遍追加、固定内存。与旧 QNRG/QNY8 容器以 magic+version 区分；flags/layout 非法、保留位/版本/头 CRC/尾 CRC/填充/截断/RUN 越界/非法 QOI 码/嵌套 tag 均有错误码并测试。
- **RGBA32**：8 像素 32 B 组；`0`=GW8_4（(R-G,G,B-G,A) 四通道宽度码），`10`=长 RUN（1..256 组），`110`=MASK+QOI RGBA 码字（INDEX/DIFF/LUMA/RGB/RGBA；color[64] 零初始化、prev=(0,0,0,255)），`111`=COPY_UP（32 B 整组等于上行；4W≤49152）；每行按模式成本选 GW8_4/MASK；短尾（W%8）= 每像素 1 bit same +（若变化）一个 QOI RGBA 码字。左状态每行清 0、按组末像素更新。
- **YUVA420P**：Y/U/V/A 四平面顺序；每平面每行 y>0 先写 1 bit COPY_ROW（整行等于上一行则复制）；行内 16 样本块：LEFT 残差（行首左值 0）全零→pending zero RUN（256 块 13 bit；余 r≥4 13 bit；r<4 写 r 个 4-bit 零 tag）；非零块比较 GH16（固定宽 {0,2,3,4,5,6,7,8}/Rice k=0..6）的 LEFT 与 UP（y>0，UP 前缀 5 bit 仅当 UP+5<LEFT），严格更小才用 UP；短尾为原始 8 bit 样本；A 全分辨率、与 Y 同几何、独立行历史/COPY_ROW。
- 与 container9：**base layout + flags bit0=ALPHA**；RGBA32 = packed RGB 族 + ALPHA，alpha 是每像素第 4 字节；YUVA420P = planar I420 族 + ALPHA，A 全分辨率附 V 后逐行；无 A 时 alpha 位 0；与 container9 草案一致，已回信。与 c99ref：已发 FORMAT 路径与短尾修订（v1 定稿以 FORMAT.md 为准）。
- 代码：[qn_qna9_common.hpp](qn_qna9_common.hpp)、[qn_rgba9.hpp](qn_rgba9.hpp)、[qn_yuva9.hpp](qn_yuva9.hpp)、[alpha9_buffers.hpp](alpha9_buffers.hpp)、[alpha9_tool.cpp](alpha9_tool.cpp)（CLI encode/decode/verify）、[alpha9_compare.cpp](alpha9_compare.cpp)、[alpha9_test.cpp](alpha9_test.cpp)、[build.sh](build.sh)、[run_all.sh](run_all.sh)。

## 4. 测试、往返与独立核对

- **`alpha9_test`：4,881 checks / 0 failures**（[results/verification_core.json](results/verification_core.json)）：25 项尺寸 × 6 图案（平滑 alpha 渐变、稀疏透明形状、随机 RGBA/alpha、常量、重复行、全透明）× 2 布局 = 300 个编码案例（150 RGBA + 150 YUVA）全部往返 exact、编码/解码模式统计一致、重编码确定；尺寸含 1×1、1×2、2×1、7×5、8×1、9×1、15×3、17×3、31×2、33×3、47×7、65×65、95×7、127×3、129×5、150×150、190×38、256×256、1×129、129×1 等极窄/奇尺寸；42 项负例（magic/header CRC/version/layout/flags/header_bytes/dimensions/payload CRC/padding/trailing/容量/raw_size/RUN 越界/COPY_UP at y0/非法 QOI 0xFD/UP on y0/嵌套 tag 15 等，含手工 crafted 位流）；1,539 条严格前缀（RGBA 与 YUVA 各 3 条流的全部 cut）全部拒绝。
- **`alpha9_compare`：45/45 项无 errors**；候选 RGBA/YUVA、QOI RGBA、QOY4 四类主码流 45/45 往返 exact；QOI RGB-only 45/45 往返 exact；SHA 与完整字节写入 [results/comparison.csv](results/comparison.csv)。45 项原始 raw 大小与 TSV 一致。
- **交叉校验（[results/summary.json](results/summary.json) 的 checks 全部 PASS）**：rows=45；all_errors_empty；all_roundtrips_exact；all_shas_64hex；legacy QOI 15/15 match 旧 TSV、总计 2,792,912；legacy QOY4 1,291,191、QOY3 817,402 匹配旧记录；round9 QOI/QOY4 的 54 条逐项字节与流 SHA-256 全部匹配 newdata `alpha_upstream.csv`（合计 25,548,046 / 11,618,036）；YUVA 的 YUV+A+32 B 头尾与实际总字节一致（误差 <2 B，仅按位/字节取整）；artifact audit 270/270 SHA、90 QNA9/45 QOI/45 QOY 框架通过。
- **独立参考与互操作（c99ref 已回）**：c99ref 按最终 FORMAT.md（含 1-bit same + QOI RGBA 码字短尾）独立实现纯 C99 单头 [qoi_next.h](<E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref/qoi_next.h>)；对拍 **round3 15 项 + round9 前 6 项 = 21 项 × 2 布局 = 42 条真实流**：C99 编码逐字节 = alpha9 C++ 42/42、C99 解码 alpha9 流 = raw 42/42、alpha9 C++ 解码 C99 流 = raw 42/42；合成 RGBA 227 例、YUVA420P 224 例（奇宽 1..33、短尾、COPY_UP 边界）编码逐字节 + 双向解码全过（详见 [c99ref/REPORT.md](<E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref/REPORT.md>)、[c99ref/results/summary.json](<E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/c99ref/results/summary.json>)，profile=timebox）。QNA9 编解码在报告之外多了一层独立实现互操作证据。**未覆盖**：round9 其余 21 项未在 c99ref 时限内对拍（仅前 6）；c99ref 为整图内存接口（非流式/固定内存）。container9 回信其 QNA9→QNC1 映射（layout0+syntax3+ALPHA=1、layout1+syntax4+ALPHA=1）已实现；在最终 alpha9 FORMAT/短尾修订后已用最终源码重编译复跑 qnc_alpha9_probe：27 checks/0 failures（RGBA 210 B/1423 bit、YUVA 241 B/1669 bit），映射/扫描顺序不变。该并行结果本报告未复跑，只作进度引用；container9 DESIGN 已同步最终短尾语法。

## 5. 实际结果

### 5.1 总字节/差/每流胜负（完整流，32 B 头尾含于候选；上游 22 B 最小开销含于上游）

| 数据集 | RGBA32 候选 B | QOI RGBA B | 差 B | 候选/QOI | W/E/L | YUVA 候选 B | QOY4 B | 差 B | 候选/QOY4 | W/E/L |
|---|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| legacy15 | 1,615,220 | 2,792,912 | −1,177,692 | 0.5783 (−42.17%) | 12/0/3 | 1,086,783 | 1,291,191 | −204,408 | 0.8417 (−15.83%) | 3/0/12 |
| round8_alpha | 10,760,269 | 12,888,896 | −2,128,627 | 0.8348 (−16.52%) | 3/0/0 | 4,627,646 | 6,823,870 | −2,196,224 | 0.6782 (−32.18%) | 3/0/0 |
| round9_holdout | 18,548,666 | 25,548,046 | −6,999,380 | 0.7260 (−27.40%) | 23/0/4 | 9,244,546 | 11,618,036 | −2,373,490 | 0.7957 (−20.43%) | 10/0/17 |
| **all_45** | **30,924,155** | **41,229,854** | **−10,305,699** | **0.7500 (−25.00%)** | **38/0/7** | **14,958,975** | **19,733,097** | **−4,774,122** | **0.7581 (−24.19%)** | **16/0/29** |

按组（实际字节 候选/上游，比值，W/L）：

| 集/组 | 项 | RGBA 候选/QOI | 比值；W/L | YUVA 候选/QOY4 | 比值；W/L |
|---|---:|---|---|---|---|
| legacy15 / real_system_asset | 8 | 565,005 / 754,118 | 0.749；5/3 | 449,305 / 395,523 | 1.136；1/7 |
| legacy15 / synthetic | 7 | 1,050,215 / 2,038,794 | 0.515；7/0 | 637,478 / 895,668 | 0.712；2/5 |
| round8 / window_cua_r8 | 1 | 1,097,302 / 1,217,277 | 0.901；1/0 | 516,689 / 592,638 | 0.872；1/0 |
| round8 / game2 | 2 | 9,662,967 / 11,671,619 | 0.828；2/0 | 4,110,957 / 6,231,232 | 0.660；2/0 |
| round9 / new_art_alpha | 4 | 12,582,257 / 16,225,445 | 0.775；4/0 | 5,830,227 / 7,123,704 | 0.818；4/0 |
| round9 / new_sprite_small | 8 | 6,880 / 7,068 | 0.973；6/2 | 12,644 / 6,316 | 2.002；0/8 |
| round9 / new_logo_small | 1 | 12,621 / 17,496 | 0.721；1/0 | 11,497 / 10,433 | 1.102；0/1 |
| round9 / new_sysres_alpha | 7 | 19,911 / 19,774 | 1.007；5/2 | 40,663 / 26,005 | 1.564；0/7 |
| round9 / new_sysapps_alpha | 7 | 5,926,997 / 9,278,263 | 0.639；7/0 | 3,349,515 / 4,451,578 | 0.752；6/1 |

### 5.2 每流严格胜负与硬约束

**RGBA32 输的 7 条（全部列出）**：

| id | 集 | 组 | 尺寸 | 候选 B | QOI B | ΔB | 候选/QOI |
|---|---|---|---|---:|---:|---:|---:|
| real_icon_ignore | legacy15 | real_system_asset | 96×96 | 3,273 | 2,903 | +370 | 1.1275 |
| real_icon_ribbon | legacy15 | real_system_asset | 256×256 | 8,943 | 8,370 | +573 | 1.0685 |
| real_icon_family | legacy15 | real_system_asset | 256×256 | 10,507 | 8,937 | +1,570 | 1.1757 |
| r9a08 | round9_holdout | new_sprite_small | 30×30 | 989 | 987 | +2 | 1.0020 |
| r9a10 | round9_holdout | new_sprite_small | 30×30 | 894 | 893 | +1 | 1.0011 |
| r9a13 | round9_holdout | new_sysres_alpha | 256×256 | 8,137 | 7,571 | +566 | 1.0748 |
| r9a14 | round9_holdout | new_sysres_alpha | 128×128 | 3,437 | 3,085 | +352 | 1.1141 |

**YUVA420P 输的 29 条**按组：legacy real 7 项、legacy synthetic 5 项（win 仅 `real_icon_splash`、`syn_alpha_ramp`、`syn_alpha_radial`）；round9 小精灵 8/8、logo 1/1、sysres 7/7、sysapps 1/7（仅 `r9a25` 输 206,364 vs 201,684，+4,680，1.023×）；round8 3/3 胜。典型损失：legacy `real_icon_family` 35,669 vs 15,913（2.24×）、`real_icon_ribbon` 30,016 vs 14,250（2.11×）、`real_icon_ignore` 8,253 vs 4,707（1.75×）、`real_icon_answer` 8,743 vs 4,712（1.86×）、`syn_text_strip_aa` 156,723 vs 147,705、`syn_sprite_flat` 57,315 vs 49,430；round9 `r9a13` 17,029 vs 8,775（1.94×）、`r9a14` 7,645 vs 4,971（1.54×）、`r9a15` 6,077 vs 4,428、`r9a16` 4,665 vs 4,023、`r9a19` 2,891 vs 2,098、一个小精灵 1,744 vs 922（1.89×）。完整 29 条及逐项 actual 见 [results/summary.md](results/summary.md) §6；每个流的 actual/Δ/比值/判定/SHA/往返见附录 A/B 与 [results/comparison.csv](results/comparison.csv)。

**归因（按数据而非猜测）**：
- RGBA：输的 legacy 3 项是典型少色/平色图标，QOI 的逐像素 RUN/INDEX 极高效；候选 MASK 每变化组至少 11 bit 前缀+mask、每流固定 32 B（QOI 22 B），在 96–256 px 图标上这些固定成本压过 GW8/MASK/COPY_UP 的收益；3 项差距 +370..+1570 B（+6.8%..+17.6%）。round9 两项小精灵仅差 +1/+2 B（≈固定开销差量级）；`r9a13`/`r9a14` 是 sysres 图标，QOI 的 INDEX/RUN 与 QOY4 的像素/块码仍更紧凑。**短尾修订后**（从 raw32 改为 1-bit same+QOI 码字），round9 RGBA 胜场由 15→23，`r9a18` 从 4,081→593（QOI 691，转胜），`r9a04` 1,504→1,036 等；证明窄宽短尾是初版主要失分点，但遗留图标类仍需像素级/更小前缀编码。
- YUVA：**总量上两个分量都赢**：候选 YUV 2.095 bpp < QOY3 2.704 bpp（0.775×）；候选 A 0.501 bpp < QOY alphaΔ 0.721 bpp（0.695×）。输的流集中在：① **小精灵 30×30**（候选 8/8 输，组比 2.002×）：YUVA 的短尾是 raw 8 bit/样本，U/V 宽 15 只剩 15 样本（1 完整块+15 样本原始尾）、A 30 样本（16+14 尾），3 个小尺寸平面每行固定 tag/尾成本高，加上 32 vs 22 B 头尾；② **小/中图标**：A 平面在稀疏、边缘变化的真实 alpha 上 GH16 16 样本块效率低（`r9a13` A=11,523 B vs QOY alphaΔ=4,261 B；`r9a14` 5,114 vs 2,032；`r9a15` 3,663 vs 1,776；`r9a16` 2,925 vs 1,532；`r9a17` 1,410 vs 963；`r9a18` 702 vs 492；`r9a19` 1,687 vs 916），且 YUV 部分在部分图标也略输 QOY3（`r9a13` 5,473 vs 4,514）；③ legacy 图标/文字/精灵同类，只有大/连续 alpha 项（splash、ramp、radial）反转。**YUVA 24.2% 总量优势来自大艺术/sysapps/game 的 alpha 与 YUV 同时大胜（如 r9a00–03 省 2.2M B、r9a20–24 省 2.2M B、round8 games 省 2.1M B），不是每类都赢。**

### 5.3 alpha 增量（同一样本、真实 A 平面/码流）

| 数据集 | QOI alphaΔ（RGBA−RGB-only） | QOY alphaΔ（QOY4−QOY3） | 候选 YUVA A 平面 | 候选 YUVA YUV 部分 | 候选 A / QOY A |
|---|---:|---:|---:|---:|---:|
| legacy15 | 1,536,244 B（1.7969 bpp） | 473,789 B（0.5542 bpp） | 365,294 B（0.4273 bpp） | 721,004 B（0.8433 bpp） | 0.771 |
| round8_alpha | 1,257,945 B（0.7219 bpp） | 1,066,212 B（0.6118 bpp） | 441,232 B（0.2532 bpp） | 4,186,316 B（2.4023 bpp） | 0.414 |
| round9_holdout | 6,719,894 B（2.1235 bpp） | 2,614,386 B（0.8261 bpp） | 2,079,402 B（0.6571 bpp） | 7,164,266 B（2.2639 bpp） | 0.795 |
| **all_45** | **9,514,083 B（1.6511 bpp）** | **4,154,387 B（0.7210 bpp）** | **2,885,928 B（0.5008 bpp）** | **12,071,586 B（2.0950 bpp）** | **0.695** |

- 口径：QOI alphaΔ = 同一 rgba32 的 channels=4 流 − 丢弃 alpha 的 RGB 三通道 channels=3 流（45 项均有 3ch 往返 exact）；QOY alphaΔ = 同一 YUV+A 的 QOY4 流 − 同一 YUV 的 QOY3 流（QOY3 只编码）；候选 YUVA 的 A 平面 = 编码器统计的 plane[3].payloadBits/8（精确到 bit 后 /8，含 A 行 COPY_ROW 标志、tag、RUN 与尾；不含公共 32 B 头尾），YUV 部分为前三个平面 bits/8；校验：YUV+A+32 B 与实际总字节差 <2 B。
- QOI 的 alpha 增量 1.6511 bpp（α 占其 7.1553 bpp 总字节的 23%），是 RGBA 候选相对 QOI 大胜的主要来源（QOI 对每个 alpha 变化像素必须用 RGBA 5 B 或 INDEX；候选可走 GW8_4/MASK/RUN/COPY_UP）。候选 RGBA 为四通道联合编码，**不能把 alpha 单独拆出**，故不报 RGBA 候选 alpha 增量；其总量 5.3668 bpp 已低于 QOI RGB-only 的 5.5042 bpp。
- 候选 YUVA A 平面在三个数据集都低于 QOY alphaΔ（0.771/0.414/0.795×；总量 0.695×）；YUVA 总输的流不是 A 总量输，而是小图标/小精灵上 A 块（尤其是 GH16 对随机/稀疏 alpha 边缘）+ 小 YUV 平面/尾成本 + 32 B 头尾的逐项分布。

### 5.4 与旧 rgb-route / 第五轮结论的关系

- 旧第五轮 alpha 块（QNXT `{2,4,5}`）在旧 15 项上 RGBA 5.213 bpp、YUVA 3.502 bpp，对 QOI/QOY4 总体输；本轮 QNA9 RGBA 1.889 bpp（legacy）/2.596 bpp（全部均值）、YUVA 1.271/2.596 bpp，在总量上反转为 −42%/−25% 与 −16%/−24%。方向符合 rgb-route 的“稀疏/平色透明 QOI 强、连续 alpha 块强”，但新 RGBA 四模式（MASK+RUN+COPY_UP）已把多数旧图标/连续 alpha 项拿下，只有少数 QOI 传统强项仍输；YUVA 仍未过小图标/小精灵关。
- 与 round9-newdata：27 项上游实际字节与 SHA 54/54 完全对上（QOI 25,548,046 B、QOY4 11,618,036 B；本方 QOI/QOY4 往返 27/27 exact；newdata 自报 54/54 exact）。round8-holdout 已用我们的 [results/comparison.csv](results/comparison.csv) 独立核对并回填其 REPORT §4（[alpha9_actual_reconcile.json](<E:/Git/qoipp/.agents/worktrees/feat-qoi-next/research/qoi-next/round9-newdata/results/alpha9_actual_reconcile.json>)）：r9a 27 行上游字节+SHA 27/27 全等、`bad=[]`，RGBA 18,548,666 B / 23 胜 4 负、YUVA 9,244,546 B / 10 胜 17 负与我们的汇总一致，并写明逐流硬约束失败（未挑图）。

## 6. 局限、未解决与下一步

1. **硬约束未过**：RGBA 7/45、YUVA 29/45 逐流大于上游；不能选择性地只报总字节或只报大图。当前定位是实验性 alpha 专用编码器，不是 QOI/QOY 普遍替代，也尚未达到“每类透明素材都可用”的门槛。若产品需要每流不败，必须增加显式帧级模式选择（例如 RGBA 对小图标回退 QOI 兼容像素、YUVA 回退 QOY 兼容路径）或继续改小图/alpha 编码；任何此类选择器都要把模式位/头尾/选择规则计入字节并全量实测，本轮没有做，不能用未测的 oracle 选择当结果。
2. **YUVA 的 A 平面与 Y 同用 GH16/RUN/COPY_ROW，没有 alpha 专用编码**：连续/块状 alpha 很省（art、sysapps、game、ramp/radial），但真实图标 UI 的稀疏/随机边界 A 块代价高（§5.2）。下一步：A 平面改用像素级 RLE/差分（或 QOY 式 2×2 块编码）、或对 A 行/小块做 COPY_ROW 之外的局部 copy；改善后再跑同一 45 项，不能只报大图。
3. **YUVA 短尾为 raw 8 bit/样本**；30×30 小精灵/小宽 U/V 的尾很贵（QOY 在 30×30 上仅 922 B 对 1,744 B）。RGBA 短尾已改 QOI 码字并显著改善；YUVA 短尾尚未改（下一步可复用 GH16 短块/Rice 短尾或 QOI 像素码），这是本轮已识别但未实现的项。
4. **固定 32 B 头尾 vs QOI/QOY 22 B**：小图多 10 B 属真实成本；本轮未为小图减头尾/减少 CRC/合并字段（container9 统一容器将处理，但 QNA9 v1 独立实验头仍 32 B；不应把“若用 22 B 头”的假设当实测）。
5. **独立实现范围**：c99ref 已提供独立 C99 互操作（见 §4；21 项×2 布局 42 条真实流 + 451 合成例全部双向逐字节），但 **round9 剩 21 项未在 c99ref 时限内对拍**；c99ref 是整图内存接口、非流式/固定内存，且不做 I420/RGB 之外跨布局转换。本目录测试为内部交叉（模式统计、往返、crafted 负例）+ 独立 Python 上游 SHA/框架审计；没有 ASan/UBSan、穷举 fuzz；只有 300 矩阵案例、1,539 前缀、42 crafted 负例。
6. **语料**：旧 legacy 15 项是历史素材（8 Windows 系统透明 PNG + 7 合成），旧 raw 已清理，由未改 corpus 脚本重建并与旧 alpha 统计/QOI 字节/QOY 总计对账一致；重建依赖本机 Windows 系统资产路径仍存在（本机验证存在，未分发源文件）。round8 3 项真实 alpha（1 窗口轻微 alpha + 2 游戏大图）与 round9 27 项新真实透明集为独立补充；总计 38 真实 +7 合成，仍没有真实视频/相机 alpha 流、没有用户自绘大量 UI 截图、没有 4:4:4/4:2:2 alpha、packed alpha 变体（ARGB/BGRA 等）、10-bit/HDR；两套 YUV 前身来源（flattened vs straight）不同但每集内对照同 raw。
7. **性能/内存**：本轮只做实际码流字节与往返/正确性，**没有解码/编码速度、P95、指令数、内存审计或 SIMD**；QNA9 是纯标量单遍参考（RGBA Encoder 固定 ~49 KB 历史 + 4 KB 输出缓冲；YUVA Encoder 两行 width + 64 KiB payload；解码输出由调用方提供/两行缓冲），尚未测真实吞吐。round9-newdata 与 c99ref 的集成、container9 的 QNC1 统一头/流式/增量 CRC 均属并行任务，未在本报告完成。
8. **上游 QOY3 只验证编码字节**：用于 alphaΔ；QOY4 主基线的往返 45/45 exact；QOY4 的 QOY 参考实现编码器/解码器通过 benchmark/ 原版封装调用，非独立重写。QNA9 的短尾修订只影响 RGBA 格式，不改变上游 QOI/QOY。

## 7. 复现与产物

```bash
# 0) 若 ignored build-alpha9 被清理（Windows Python 3.10 + Pillow/numpy）：
python research/qoi-next/alpha9/rebuild_alpha_corpus.py   # 重建旧 15 项到 build-alpha9/round3_alpha_rebuild
python research/qoi-next/alpha9/prepare_alpha9_items.py   # 写 round8_alpha raw + items_alpha9.tsv（用 round9 已落盘数据）
# 1) WSL：
bash research/qoi-next/alpha9/run_all.sh
# 等价分步：
bash research/qoi-next/alpha9/build.sh
taskset -c 3 bin/qoi-next-research/build-alpha9/alpha9_test --out research/qoi-next/alpha9/results/verification_core.json
bin/qoi-next-research/build-alpha9/alpha9_compare \
  --root "$PWD" --items research/qoi-next/alpha9/items_alpha9.tsv \
  --results research/qoi-next/alpha9/results --dump bin/qoi-next-research/build-alpha9/streams
python3 research/qoi-next/alpha9/verify_artifacts.py
python3 research/qoi-next/alpha9/summarize_alpha9.py
```

| 产物 | 内容 |
|---|---|
| [FORMAT.md](FORMAT.md) | QNA9 v1 bit-exact 规范、alpha 标志/扫描顺序、错误码、container9 映射 |
| [results/comparison.csv](results/comparison.csv) | 45 行逐项 actual/bpp/SHA-256/往返/上游 QOI/QOY4/QOI3/QOY3/alphaΔ/判定/errors |
| [results/summary.md](results/summary.md) / [summary.json](results/summary.json) | 分组/总计/alpha 增量/逐项/输流表、全部交叉校验 PASS（含 round9 逐项 SHA 对 newdata 54/54） |
| [results/verification_core.json](results/verification_core.json) / [verification_core.log](results/verification_core.log) | alpha9_test 4,881 checks / 0 failures |
| [results/artifact_sha_check.json](results/artifact_sha_check.json) | 独立 Python hashlib/zlib 复核 270/270 SHA、QNA9 90/90、QOI 45/45、QOY 45/45 framing |
| [results/comparison.log](results/comparison.log)、[results/ENV.txt](results/ENV.txt) | 运行日志与环境/负载 |
| `bin/qoi-next-research/build-alpha9/streams/` | 90 条候选 QNA9 流 + 180 条上游/对照流（QOI RGBA/RGB、QOY4/QOY3）；`ref` 源 raw 在 build-alpha9/round3_alpha_rebuild、round8_alpha 与 data/round9/alpha |
| [rebuild_alpha_corpus.py](rebuild_alpha_corpus.py)、[prepare_alpha9_items.py](prepare_alpha9_items.py)、[items_alpha9.tsv](items_alpha9.tsv) | 旧语料重建、三集 TSV、来源与 alpha 统计 |
| [alpha9_compare.cpp](alpha9_compare.cpp)、[alpha9_test.cpp](alpha9_test.cpp)、[alpha9_tool.cpp](alpha9_tool.cpp)、[verify_artifacts.py](verify_artifacts.py)、[summarize_alpha9.py](summarize_alpha9.py)、[build.sh](build.sh)、[run_all.sh](run_all.sh) | 源码/脚本 |

未执行 git add/commit/stage；未改分配范围外目录（`research/qoi-next/alpha/` 旧第五轮目录只读参考，`research/qoi-next/rgb8/`、`yuv8/`、`benchmark/`、`third_party/`、`bin/qoi-next-research/data/round9/` 均只读；只向 `build-alpha9/` 与 `data/round9` 之外无写入）。


## 附录 A：逐项 RGBA32 实际流（候选 QNA9 layout 0 vs 原版 QOI channels=4）

全部数值为完整流字节数；Δ=候选−QOI；RT=解码结果与同一 rgba32.raw 逐字节比较；error 列为空表示无错误。SHA-256 同时被 Python hashlib 重新核对（270/270 全部匹配，含 QOI RGB-only / QOY3 control）。

| id | set | W×H | 真实/合成 | alpha min..max | 候选 B | 候选 bpp | QOI B | QOI bpp | ΔB | 候选/QOI | 判定 | RT | 候选 SHA-256 | QOI SHA-256 |
|---|---|---|---|---|---:|---:|---:|---:|---:|---:|---|---|---|---|
| real_icon_answer | legacy15 | 96×96 | real | 0..255 | 2815 | 2.4436 | 2994 | 2.5990 | -179 | 0.9402 | cand_smaller | exact | 1abba9c71529fb7aca006e9993cc957d63b24e65380b1d2efd1f87456792d92a | d1d87f57121173b2d8942fa9383a9e0eb9303889106c45de130a062c91ba896d |
| real_icon_ignore | legacy15 | 96×96 | real | 0..255 | 3273 | 2.8411 | 2903 | 2.5200 | +370 | 1.1275 | cand_larger | exact | 468da2151971f7c1159f1169dc2e1b6a175193aeb7bc2c938acea4b9a61e2800 | c2b2797987009970d71a2957afbd9313687e74bc5234c9e83dad1935d15f6583 |
| real_icon_ribbon | legacy15 | 256×256 | real | 0..255 | 8943 | 1.0917 | 8370 | 1.0217 | +573 | 1.0685 | cand_larger | exact | c1291be93cb4e802a146422dca565a92e5129adfc0336914fce50260ce29fc33 | 1da6e634508077bf0c0dd83465624046c0d22e0164dd8f43769d06f51d254bf8 |
| real_icon_family | legacy15 | 256×256 | real | 0..255 | 10507 | 1.2826 | 8937 | 1.0909 | +1570 | 1.1757 | cand_larger | exact | 3a1a3c1a473983201cce6832dfd0c389f4884b08a019cf37092e4b70961f29ce | 0ed5b3228e4075ee0b98adbe7727adb4ce8b08591893f1551d478cf4d047c2cd |
| real_icon_tinytile | legacy15 | 284×284 | real | 0..255 | 22925 | 2.2739 | 39387 | 3.9067 | -16462 | 0.5820 | cand_smaller | exact | 4025d1f52cc1a34a03dff6282362df6db7da4b53f6255a8de391180147b747b7 | f138e4bd45e9eb8809526b42c3ce9fa1fa08e95c98d551c98321dc1e47fe599d |
| real_icon_splash | legacy15 | 2480×1200 | real | 0..255 | 82587 | 0.2220 | 180814 | 0.4861 | -98227 | 0.4568 | cand_smaller | exact | b88763e0bae1fae3261e051eb7394786cf998da130a00995d6ad843126a6b851 | af2a92409477df47911d3562ec26836f20d9757986d9f1eeca58471a60c5a649 |
| real_icon_icecream | legacy15 | 1080×1080 | real | 0..255 | 322323 | 2.2107 | 379861 | 2.6054 | -57538 | 0.8485 | cand_smaller | exact | 1613fe7644195e1c8c78da2b8f0a6b244f2aef2158d762a3e32ff7735bba6007 | d852d0a22e4358033d0bafdd32183cb0fa087ed5174c7c83b2e45689b24e07fe |
| real_ui_card_paused | legacy15 | 414×260 | real | 64..255 | 111632 | 8.2967 | 130852 | 9.7252 | -19220 | 0.8531 | cand_smaller | exact | 0c1bb4afdf67b2236da34afa8c876323ea98e2538e06a7de6940fe7904398483 | ffed783d65842f060484b42cb29b981006fcf1200d24ee9822c241b4b05b625d |
| syn_text_strip_aa | legacy15 | 1536×384 | synthetic | 0..255 | 86244 | 1.1698 | 103937 | 1.4097 | -17693 | 0.8298 | cand_smaller | exact | 90192d2b852001b3fa891bebb30a0691ea187eafbf0ca1b4f5fa1583c0f89781 | 30436ab4d92e96ca6e19e31f94ef7a3602b41d28a6545b370ee891db8ac240dc |
| syn_alpha_ramp | legacy15 | 1024×512 | synthetic | 0..255 | 521452 | 7.9567 | 891522 | 13.6035 | -370070 | 0.5849 | cand_smaller | exact | bbfb0f4ef95f775c2492952fce2d3b5b9c24a521b30cf9cfded6f7d98dcbc40b | 5c507ae745d83be00fa23accda292c986ac272c9a590ede0e93a4f21cc91331e |
| syn_alpha_radial | legacy15 | 768×768 | synthetic | 0..231 | 387490 | 5.2557 | 978682 | 13.2742 | -591192 | 0.3959 | cand_smaller | exact | d88021ad356c2321ce0cf5e230b34a6645f31f2d11243760e0fb57c43f139f58 | 9f062973605a488ae1c20d30f5bd27a648171291baeaf0779429d38d8b75e242 |
| syn_sprite_flat | legacy15 | 512×512 | synthetic | 0..255 | 17093 | 0.5216 | 21201 | 0.6470 | -4108 | 0.8062 | cand_smaller | exact | 2c97fc0abbfa53f93544b2eeb634c8e8048a506095bf69924322de70a7eb593b | 33e718740dee988009c435a1574ec17442dfeba5973699f0d4720e0cad7faf2f |
| syn_icon_antialiased | legacy15 | 512×512 | synthetic | 0..255 | 37223 | 1.1360 | 41286 | 1.2599 | -4063 | 0.9016 | cand_smaller | exact | 52a0237bec8158d49f9183958f5588db5c660ffc6fc5344d636189d0e31cddbe | 4c12332e61bba11e6932831a7e740f6d8ac8006095961bed5c4d211412be5069 |
| syn_flat_transparent | legacy15 | 256×256 | synthetic | 0..0 | 354 | 0.0432 | 1081 | 0.1320 | -727 | 0.3275 | cand_smaller | exact | 7a76ae1325e7121d68b2d31f5912712c5f3a65dc56458b809d55be40f8a9a535 | 7ab21ef9a3208f4712a0834362f344a9ff6bae887bf840d2582c69400b456a42 |
| syn_flat_semitransparent | legacy15 | 256×256 | synthetic | 128..128 | 359 | 0.0438 | 1085 | 0.1324 | -726 | 0.3309 | cand_smaller | exact | 00f278454dfc8cdcf81491f32f68499a656a60f47ed18f67371e90f59f4baa4e | a056c12209436733de6e063c4c17d27f9137274a5e9d4aca921f5d87d0bdafb8 |
| r8win00 | round8_alpha | 1282×721 | real | 8..255 | 1097302 | 9.4971 | 1217277 | 10.5355 | -119975 | 0.9014 | cand_smaller | exact | 55cd9be56eaec47a63405dca401608c39961d6bf7fcec9aecd61988a2dcbd8b0 | 61ed4b19f19b7e455a1448a0188fab78e5cb1a9b3aeace0677d99ae879694afc |
| r8game09 | round8_alpha | 3840×1824 | real | 0..255 | 4328960 | 4.9444 | 5339745 | 6.0989 | -1010785 | 0.8107 | cand_smaller | exact | 996eb926ce83d5ca4a079e45db4a290ce43f4f86f5095e7b04921296f4826e9f | 13fe9b4609ffbea5d3718660bedc148270d96f58303b04051540c99a17ca8b86 |
| r8game11 | round8_alpha | 3541×1698 | real | 0..255 | 5334007 | 7.0971 | 6331874 | 8.4248 | -997867 | 0.8424 | cand_smaller | exact | 30d0d042be5ceb1a9cc1fc42c9cb688aab926512ec0d2643b556d4ba4c2a755a | 89c7b95ac6d64a803555be7661e5fe1e6b90797b7ba43cc94e8104b454d61a32 |
| r9a00 | round9_holdout | 1152×2048 | real | 0..254 | 2767951 | 9.3857 | 3691162 | 12.5161 | -923211 | 0.7499 | cand_smaller | exact | a586eac65a1b5c4670e0235ca5b5908588134c835cee03214f73afbe5ba7c4c8 | 3894060567ce10e5ff01b2d3b2223dd484eef524b37cc9705430f1caa9c02ee5 |
| r9a01 | round9_holdout | 1152×2048 | real | 0..254 | 3547808 | 12.0301 | 4448813 | 15.0852 | -901005 | 0.7975 | cand_smaller | exact | 12935f206a6503d29f0be1daebd0fb6781da4b6479e175b8d798739412d6d127 | 0b4945946093f0bbee2f486fd5e4983a00c34d2783e1423bd57592b860e9b779 |
| r9a02 | round9_holdout | 1152×2048 | real | 0..254 | 3620415 | 12.2763 | 4705220 | 15.9547 | -1084805 | 0.7694 | cand_smaller | exact | 21c92dafaeca64396b219e597cb4ff04404af8e2d4af2f0d28e46d224f7078d1 | 7775e35e6238f6f105dceb7e8d5a7361f9f314506ea28eacb3b563043143e3c6 |
| r9a03 | round9_holdout | 1152×2048 | real | 0..254 | 2646083 | 8.9724 | 3380250 | 11.4619 | -734167 | 0.7828 | cand_smaller | exact | 1dfef1fd0374e0655d89e2e374dcbb05a1825929c60626b06f57b18700d79d06 | 71234d7226f093c26a9310e9bce3d93bb6e2dc3463f4798e3057e4470df5eb7b |
| r9a04 | round9_holdout | 30×30 | real | 0..255 | 1036 | 9.2089 | 1054 | 9.3689 | -18 | 0.9829 | cand_smaller | exact | 1b3b22822857933151948003e1e5335af13b280272876053a776b3038fc29b70 | 5d44e3e52f7b6880b3f12e76a26cc04f1bfb85afd6cbe94babd8117cab5a2c37 |
| r9a05 | round9_holdout | 30×30 | real | 0..255 | 693 | 6.1600 | 721 | 6.4089 | -28 | 0.9612 | cand_smaller | exact | c64344f07d76e68ec0cf46b3ac36aedbb3298b60f19f000fc2b845ab67b825fe | 8531a3a1c2214e1f14bc4cb49f0f3642c682c6b6258cb4c6f0b8875efde96cff |
| r9a06 | round9_holdout | 30×30 | real | 0..255 | 710 | 6.3111 | 735 | 6.5333 | -25 | 0.9660 | cand_smaller | exact | f5f12ef00d33d2c698443854832e867d9daf371eb9d0d0fb954307230ea8c1e7 | 06585579f2174bb33d3a69250a781706d237a08986be2d3f628015a464a7d076 |
| r9a07 | round9_holdout | 30×30 | real | 0..255 | 1006 | 8.9422 | 1027 | 9.1289 | -21 | 0.9796 | cand_smaller | exact | bd57cd04037db11a94d48a717fcb3cee870cd1fa33849b65d9332a0f19c39485 | bd5bcaf1ad88f54a86d66d14f7c5f815d2ee209189434fe2fe52485c22c7435a |
| r9a08 | round9_holdout | 30×30 | real | 0..255 | 989 | 8.7911 | 987 | 8.7733 | +2 | 1.0020 | cand_larger | exact | 202b56cd022e5968afd9b524279f0021ea6f087df2be5bcf8422fe1e1ed1ae4a | 2085af2c1a7e25920d8ce5c5eaaa828bc78d540780ecda87b622c74f3085607a |
| r9a09 | round9_holdout | 30×30 | real | 0..255 | 835 | 7.4222 | 846 | 7.5200 | -11 | 0.9870 | cand_smaller | exact | e7d04bfcc4872e2a09400b5295bfde90284a06623759937094ac31882db9d32b | 0679d7444eda536b1722c0baa56f75754fa2988956de5b9981016d6b22e942fd |
| r9a10 | round9_holdout | 30×30 | real | 0..255 | 894 | 7.9467 | 893 | 7.9378 | +1 | 1.0011 | cand_larger | exact | 1ad9fb7298ddbbf8978723ffdaba85c6439381e511d51d68866f4b60226e41a1 | 6af845cc498182773ea9e55827d57a09d964fa6a436d28fece27e5d464920977 |
| r9a11 | round9_holdout | 30×30 | real | 0..255 | 717 | 6.3733 | 805 | 7.1556 | -88 | 0.8907 | cand_smaller | exact | 13504013a2cddfa48deecd1d17e1d673318b71e1b4bca1ad68ea59d974632d72 | ab1f5d22ee3d6c947555b4c6a2158250de67463e2b6e8b345cc338b62e5517c9 |
| r9a12 | round9_holdout | 190×38 | real | 0..255 | 12621 | 13.9845 | 17496 | 19.3862 | -4875 | 0.7214 | cand_smaller | exact | cef7b6c4c0bbdf2ba09647d06feefce3d34d2d6aa229509fe848b2a5739b1c59 | f6586f8eda62307a51111624958abceb4f94d953e4483fd1d3e7b29d6d11ef1e |
| r9a13 | round9_holdout | 256×256 | real | 0..255 | 8137 | 0.9933 | 7571 | 0.9242 | +566 | 1.0748 | cand_larger | exact | 76d7c97cb3818f32ebf947d7a31107ad73dc732a6edac4428016232a163e4d2d | 6d93f796d448927566df479edd50671e3e167c269ddcdf338890d614a8ccdaf5 |
| r9a14 | round9_holdout | 128×128 | real | 0..255 | 3437 | 1.6782 | 3085 | 1.5063 | +352 | 1.1141 | cand_larger | exact | f309e56d813720e7f9a491682d7d8f8f737a61ff636934b741b03474691b24b6 | 131cb772204a8ad4a423fd51afbbdc8518a3c4a4a213a6f427e5288daa06e5d3 |
| r9a15 | round9_holdout | 176×176 | real | 0..255 | 3065 | 0.7916 | 3318 | 0.8569 | -253 | 0.9237 | cand_smaller | exact | a14c0d13073ed5789bac62151a6572633936947a02548600b7bbb4d87c24fe83 | 4263490a9171524231348c5c32af643fc02b56b6aa13ded42046b83d0f3dff35 |
| r9a16 | round9_holdout | 176×176 | real | 0..255 | 2528 | 0.6529 | 2663 | 0.6878 | -135 | 0.9493 | cand_smaller | exact | 1305c26c81f3efba093992be1a7ccd8198cd68187177dfd281b7378620b099b4 | a51ef0e9cb44600142aed7674a2fb9eb5ee8c02d1518d8b193b0434ea14bf929 |
| r9a17 | round9_holdout | 50×50 | real | 0..255 | 995 | 3.1840 | 1133 | 3.6256 | -138 | 0.8782 | cand_smaller | exact | 7012ec8b6e1e367c8823cd862185a2958d1dc1850d519977caad01955108cc07 | 1c54aebfc8fca55ad934eddf51c8893d7e320d3da9436ee50a5716c63062aa96 |
| r9a18 | round9_holdout | 150×150 | real | 0..255 | 593 | 0.2108 | 691 | 0.2457 | -98 | 0.8582 | cand_smaller | exact | 245d6fc26f9badd5326a3b9de13c70b404c9081501c6d4d2df90e5ba89d7cff0 | f1561eef854231723a888f69efa7ce28d6c1837f51400bf2deefb02bc9774d3b |
| r9a19 | round9_holdout | 72×72 | real | 0..255 | 1156 | 1.7840 | 1313 | 2.0262 | -157 | 0.8804 | cand_smaller | exact | f28c2757b1647694c295b59647948377bdde96900715772a438d7522f29d387e | 8fd2f08550f6a20a2e578447e904feb246ca8947d54735d76e17496e54c6c4f1 |
| r9a20 | round9_holdout | 1536×1536 | real | 0..255 | 1589171 | 5.3886 | 2556127 | 8.6674 | -966956 | 0.6217 | cand_smaller | exact | 935a61a600dcaaed883f5995c968bd283c685a085dc07319b92fb5ab1ba07854 | 749ffd7b864eb5ed6d1c187f3d0964d645d2474caa798256a3782421b03834cb |
| r9a21 | round9_holdout | 1536×1536 | real | 0..255 | 1468375 | 4.9790 | 1938922 | 6.5746 | -470547 | 0.7573 | cand_smaller | exact | fca7329affdd92e700ef09625ce21f9f68eae7c8b9826658713fd9e03af0a0a9 | 2f1bb912e06d29d554711911de6c51efcd37a8cc476829f27bbdca372f1361b7 |
| r9a22 | round9_holdout | 1536×1536 | real | 0..255 | 2130798 | 7.2252 | 3707442 | 12.5714 | -1576644 | 0.5747 | cand_smaller | exact | 717de464597ff8450862f930956f1feae84b62e0323e5e5a6a8b0753224112aa | 9335832972c06ae039d12a71a27c209e7bfc0bc12a0e9e598cb4650e853f12e5 |
| r9a23 | round9_holdout | 2480×1200 | real | 0..255 | 121536 | 0.3267 | 221664 | 0.5959 | -100128 | 0.5483 | cand_smaller | exact | 0e9e47358a20719af791b47112db0f9c5b7d2e995a8837c15b89472698894f3a | f3936aace8701dae6355733e2f7542e502bc9d2af1afe02f55320bfdf8a21b69 |
| r9a24 | round9_holdout | 2480×1200 | real | 0..255 | 154600 | 0.4156 | 256574 | 0.6897 | -101974 | 0.6026 | cand_smaller | exact | b3544e0c5a120c7a715a3af526ead29db86c1b84e8859e31eb35c96d2ee49974 | 7da04c5e964eabfc1f53f2e8497c811de87e8799098516b151c09d417bf5fd2f |
| r9a25 | round9_holdout | 1208×1224 | real | 0..255 | 116529 | 0.6305 | 172793 | 0.9349 | -56264 | 0.6744 | cand_smaller | exact | f16fb24ecad3087a2a51ddc59c16201de90fb94be29c8f994a862d6e44519b6e | 7ad2eb51cc15026a0138a552087457ebb0201c8eb46940e617c5ece97341eb5d |
| r9a26 | round9_holdout | 1224×966 | real | 0..255 | 345988 | 2.3410 | 424741 | 2.8738 | -78753 | 0.8146 | cand_smaller | exact | 5d7e99c0fcc15adfb685b40d92898e6497681b69a6560e0467026d9d5c4e13f6 | aef2c02ba9a8dc3878acc78bec7d5d41c8f6397f906a95e2a563186b395bcbb1 |

## 附录 B：逐项 YUVA420P 实际流（候选 QNA9 layout 1 vs 原版 QOY channels=4 YCbCr420A）

全部数值为完整流字节数；Δ=候选−QOY4；QOY4 往返为 qoy_ref_decode_blocks(...,4) 回块后与输入块逐字节比较（45/45 exact）；候选 A bpp 来自编码器逐平面 payload bits（含 A 行 copy 标志、tag、RUN、尾）；QOY alphaΔ = QOY4−QOY3（同一 YUV 的 3 通道完整流）。

| id | set | W×H | alpha min..max | 候选 B | 候选 bpp | QOY4 B | QOY4 bpp | ΔB | 候选/QOY4 | 判定 | RT | 候选 A bpp | QOY alphaΔ B | 候选 SHA-256 | QOY4 SHA-256 |
|---|---|---|---|---:|---:|---:|---:|---:|---:|---|---|---:|---:|---|---|
| real_icon_answer | legacy15 | 96×96 | 0..255 | 8743 | 7.5894 | 4712 | 4.0903 | +4031 | 1.8555 | cand_larger | exact | 3.4196 | 1740 | 7501555f928901673fe54b73f0fc11e002f1535f954286ee7b5322231e7957de | 8743e1bdbbc99f8185c13f9f31832e82bbad147b390a24400af52a2a9a2a3070 |
| real_icon_ignore | legacy15 | 96×96 | 0..255 | 8253 | 7.1641 | 4707 | 4.0859 | +3546 | 1.7533 | cand_larger | exact | 3.1141 | 1854 | c330f10be4c059a5a50de025e727d1932ad5f6b4f908066eaf69df1071ff25a9 | a426de397188ed953a28da807b203ea53333c48f962a7133f97cbcc9490ac846 |
| real_icon_ribbon | legacy15 | 256×256 | 0..255 | 30016 | 3.6641 | 14250 | 1.7395 | +15766 | 2.1064 | cand_larger | exact | 1.6353 | 5233 | e05463f8b08290c7c9f382896be111a081047f011485053934ca09dfe64ecff0 | 147d067ec208b1ea285bacc5d6bc758025300f2ac7486a9236eb1659e1634144 |
| real_icon_family | legacy15 | 256×256 | 0..255 | 35669 | 4.3541 | 15913 | 1.9425 | +19756 | 2.2415 | cand_larger | exact | 1.8984 | 5731 | c89106e39c36c395e3738344905b77e7f52db6356cdbd8b8b49431f471285f28 | ef2418fac74df52050999d9b0739e4f8b1acb1e6add458512736938897807c20 |
| real_icon_tinytile | legacy15 | 284×284 | 0..255 | 26588 | 2.6372 | 23336 | 2.3146 | +3252 | 1.1394 | cand_larger | exact | 1.0513 | 10966 | 485ad4a3f12494cc9d938c7ca9c7d34a72123c4d703721ceb0bd1e6c18f4cc06 | b4a5669118562cac494a3f16e36bd4fc9bfa8688c8f790bab530db73edbe94a6 |
| real_icon_splash | legacy15 | 2480×1200 | 0..255 | 74747 | 0.2009 | 80191 | 0.2156 | -5444 | 0.9321 | cand_smaller | exact | 0.0648 | 31947 | c3bddd9f05ef1ebe47c5d8358525808daf540916c858e9e38091465ea077d392 | a2a9c69d68a755aa7deaf88187692502057b3652c9669e677ac0b1ccfdd00325 |
| real_icon_icecream | legacy15 | 1080×1080 | 0..255 | 208574 | 1.4305 | 198239 | 1.3597 | +10335 | 1.0521 | cand_larger | exact | 0.2406 | 18034 | 214ccfc61182a2928971dc12beb6c859383f4bd751a3456d22733d7e9a5caad1 | 928e9fd108b5a482a0c67c8008ffc6570b7f6994dcad910f095e06e69efd4d5e |
| real_ui_card_paused | legacy15 | 414×260 | 64..255 | 56715 | 4.2152 | 54175 | 4.0264 | +2540 | 1.0469 | cand_larger | exact | 0.0057 | 505 | a4eac6073710b43fc18c07436233f59fa44cdcdb03c8b12b3237deb9c751bb22 | 546c1225e4091bd9b3608ebf87d5c7b0962bcbd686e477cc6592858d092d82c2 |
| syn_text_strip_aa | legacy15 | 1536×384 | 0..255 | 156723 | 2.1257 | 147705 | 2.0034 | +9018 | 1.0611 | cand_larger | exact | 0.9153 | 59903 | 11d87c0f6e0e917b00bc4f0f593cb53449da63f46ab5c7e129f948e41804816f | 82e9a2cf55279cfe560f31896e223cd9fe3303918ed7df96851baf24d5dfa5a3 |
| syn_alpha_ramp | legacy15 | 1024×512 | 0..255 | 173419 | 2.6462 | 329364 | 5.0257 | -155945 | 0.5265 | cand_smaller | exact | 1.1783 | 142541 | 691018a53b5749dfce24797bb02954b6f0b1bd83fee7dd94ff90c1ad8649891e | 3ab924842c33ae0a52073219eb99e9fa975b34d8c91dd6472ff54b2fdeb08a43 |
| syn_alpha_radial | legacy15 | 768×768 | 0..231 | 204878 | 2.7788 | 339462 | 4.6042 | -134584 | 0.6035 | cand_smaller | exact | 1.2737 | 175227 | a3bc35a28218ac34b3359034d3b5610ff8b9dc2237b85e776172529266652198 | e61da50a8113cb1ff9fd34598d9ce64e9cff84d7ef198861961c771b1d1df450 |
| syn_sprite_flat | legacy15 | 512×512 | 0..255 | 57315 | 1.7491 | 49430 | 1.5085 | +7885 | 1.1595 | cand_larger | exact | 0.4290 | 11734 | 0518ff0cabc082edc637654190094199f93a8f279d13c3bb8174fa5db4634b32 | 303aca3c33872ea2c707132bf2ea18fbea0b0e8539972ef89929197904aa07f6 |
| syn_icon_antialiased | legacy15 | 512×512 | 0..255 | 44794 | 1.3670 | 29639 | 0.9045 | +15155 | 1.5113 | cand_larger | exact | 0.1890 | 8370 | 685ca01bc027f54509e0a0df225fd49d694b26907282baf25d6707a5057cdc9f | fb17d23ba00e1900cc922a4b009f940442992265d803afdb8ff1ed1e5865dd88 |
| syn_flat_transparent | legacy15 | 256×256 | 0..0 | 168 | 0.0205 | 34 | 0.0042 | +134 | 4.9412 | cand_larger | exact | 0.0041 | 2 | 82a5fd5bcd762e6280317920072ad3ba52b6e189e3273dc18f09daed22aa7f47 | f595a107f26eeaf5bb99ce4e5b61edadbb1945b2eab651ee5332f1eaa71e92ba |
| syn_flat_semitransparent | legacy15 | 256×256 | 128..128 | 181 | 0.0221 | 34 | 0.0042 | +147 | 5.3235 | cand_larger | exact | 0.0056 | 2 | 8b7bc1b053f59dbf94eeb97e362b14e66e05adb37a57aac7ad65811ceb68a788 | b22e183f86be72d7204508551ab6d8d2cb389ae1f4191f096883c8de1ed2d627 |
| r8win00 | round8_alpha | 1282×721 | 8..255 | 516689 | 4.4719 | 592638 | 5.1293 | -75949 | 0.8718 | cand_smaller | exact | 0.0053 | 5256 | 562655b0eeb19bcb8567c50d05d1b343ca279c7b6d5436cad176a48fa9d571c4 | e9aa69c3c2697ca7d89e613f08c1b5c5d6d90abf1b2c632e45b70fa5b6dc815f |
| r8game09 | round8_alpha | 3840×1824 | 0..255 | 1836357 | 2.0974 | 2963170 | 3.3845 | -1126813 | 0.6197 | cand_smaller | exact | 0.2612 | 558426 | a0b4e5944aa6031922405c652cd4ae7a797b123b646feda58da9eea3e82e91a2 | 50db4414c31d3239e9b3ddf70086bca204154c62d30cef059cd2be94ad20086d |
| r8game11 | round8_alpha | 3541×1698 | 0..255 | 2274600 | 3.0264 | 3268062 | 4.3483 | -993462 | 0.6960 | cand_smaller | exact | 0.2820 | 502530 | 392a0f5fb5bd2d13822c2b15f506985f2c6388d3f5fd5111eac96b2d84ba18a5 | ec78f802a40624cb090c8d7d710b60a6114a510fcf31594188f2b818bc0af411 |
| r9a00 | round9_holdout | 1152×2048 | 0..254 | 1252698 | 4.2477 | 1611361 | 5.4639 | -358663 | 0.7774 | cand_smaller | exact | 0.8319 | 236816 | 379aa985ff84ef1498768433d912011e4245a728804478f6105c7a4aac3964b3 | e5e9ea732a3bcc5c332121fc52af2355f2d584cf9751603c36dada33c5c6808e |
| r9a01 | round9_holdout | 1152×2048 | 0..254 | 1644726 | 5.5770 | 1931666 | 6.5500 | -286940 | 0.8515 | cand_smaller | exact | 1.0590 | 313454 | 0597404b8f4d3fbb1a2ab52e00f252a6ddcd173f025622abaaa40f53edf5b025 | 6270aa52694a5eaed6b35b9d9bd7ca63458b9572a8176fa9e345c392b1cde259 |
| r9a02 | round9_holdout | 1152×2048 | 0..254 | 1760791 | 5.9706 | 2058202 | 6.9790 | -297411 | 0.8555 | cand_smaller | exact | 1.1076 | 319235 | 118f03ecf71fd540f5b77634ef79329b4ada3929db632ce1a45fe02fc6ffedf4 | c5bdbbdf80b1295f62665da875087a5652119809c9835e1ecee13c9d7d55e8ab |
| r9a03 | round9_holdout | 1152×2048 | 0..254 | 1172012 | 3.9741 | 1522475 | 5.1625 | -350463 | 0.7698 | cand_smaller | exact | 0.6473 | 174870 | a1a8e687e1e209c995cef1929f330114c869ad06640f008021ff6a940d3dbffe | 024a231cac848092d148641b20b9f688d8356445bba475383aeff75ef984bb64 |
| r9a04 | round9_holdout | 30×30 | 0..255 | 1744 | 15.5022 | 922 | 8.1956 | +822 | 1.8915 | cand_larger | exact | 5.4689 | 312 | 084bc702f79d3fa73c65b9447b81c2a3866f3085ca47b0ea739d63daae2859b3 | ce9ee4c6da0effd3bf7843baf970dd4543699183d8ef666ac351aa81b7006bbb |
| r9a05 | round9_holdout | 30×30 | 0..255 | 1529 | 13.5911 | 598 | 5.3156 | +931 | 2.5569 | cand_larger | exact | 5.4211 | 292 | d696abbb3ec2c88fe080f65af0b6b00931476e5eae2dbb55a131b2b0001f681e | f8ba27c2c9bbe03cdd1acdc84ff37e5b31e3fab0929acf2f8522ec67146d5f6c |
| r9a06 | round9_holdout | 30×30 | 0..255 | 1443 | 12.8267 | 655 | 5.8222 | +788 | 2.2031 | cand_larger | exact | 5.4611 | 291 | 43657edd89418e85514e846f727437f585f81fd67d1ca4108e483ba9ec091798 | 2a2d4f6c31fd56e4e45565fefdc2687e91792a51126935aa64f0aeb0479c642f |
| r9a07 | round9_holdout | 30×30 | 0..255 | 1573 | 13.9822 | 923 | 8.2044 | +650 | 1.7042 | cand_larger | exact | 5.4044 | 294 | a5543d8190ca8e741c0426d5266f39fd134638c2f0ddee2d5ffeb41c8257bc22 | 8292abcf8e5cc5df30413cb50e63e4b7d361a7af46b1a92d62cd5998a495621c |
| r9a08 | round9_holdout | 30×30 | 0..255 | 1878 | 16.6933 | 922 | 8.1956 | +956 | 2.0369 | cand_larger | exact | 6.0622 | 309 | 15d4cb436a0d224ccd1b907c95d109ac4c497e335a2d56a0ddd40f1a61f482aa | 18a6ee326f41018cfd309865f892e4ec418da91c9172dc8c7d9ee16d38ec3c0a |
| r9a09 | round9_holdout | 30×30 | 0..255 | 1665 | 14.8000 | 726 | 6.4533 | +939 | 2.2934 | cand_larger | exact | 5.6833 | 321 | a25a5ebcc86673b33002e1e8ef44e172f176d8c3899d1fd0da6150a09270f794 | 57ef2578ad964a8970eb4722d9a0e0b8eb55073f094ca3a531edcea405fb67c1 |
| r9a10 | round9_holdout | 30×30 | 0..255 | 1603 | 14.2489 | 772 | 6.8622 | +831 | 2.0764 | cand_larger | exact | 5.1678 | 285 | bfc6cf35608fa1560df37ac6c54e404d829811899e9158e4c775b557222f80f7 | fdc447555d723f38bf798cd6b6ea2268e1ccbe76372f89d79e45a2c3ceb9d16b |
| r9a11 | round9_holdout | 30×30 | 0..255 | 1209 | 10.7467 | 798 | 7.0933 | +411 | 1.5150 | cand_larger | exact | 5.2389 | 293 | 50295934ec4878059c068c0f650c5943a72f1b584ea83ca1c5d6222f5c5dded8 | 6eb22a2227268fd4d1e5012e8bc96a9eb7a3efa66f6b443a1fdb4727786b3762 |
| r9a12 | round9_holdout | 190×38 | 0..255 | 11497 | 12.7391 | 10433 | 11.5601 | +1064 | 1.1020 | cand_larger | exact | 5.3127 | 4596 | b6f36237bb6a456d0294aaf36eb6d8c76f28cde8ea53957467e95fe805c30b23 | fa3dcee62510994696d605ec25abdcfc59f89f38eca7f22a0c23611b6329b360 |
| r9a13 | round9_holdout | 256×256 | 0..255 | 17029 | 2.0787 | 8775 | 1.0712 | +8254 | 1.9406 | cand_larger | exact | 1.4066 | 4261 | 46732e8f6ee9d4a1fb07b6765faa4fd38d394bc91eb32ac6e6b999d4f29fa48c | bb9774caf0d0a69ff7f744ec0654881d0eea236fee6aa4e358cb540ba098adde |
| r9a14 | round9_holdout | 128×128 | 0..255 | 7645 | 3.7329 | 4971 | 2.4272 | +2674 | 1.5379 | cand_larger | exact | 2.4970 | 2032 | 36b6010000974b0d243faf43f6b022df0c55efbdd80bdeb133d485ee2c6e376a | 214f76d6b7a286a0578c0292a7a846b0c493a5578ef674931aa76cb3d59dba00 |
| r9a15 | round9_holdout | 176×176 | 0..255 | 6077 | 1.5695 | 4428 | 1.1436 | +1649 | 1.3724 | cand_larger | exact | 0.9459 | 1776 | 2f6464906afce61761efdd18ae0ab58a5c0eb7c7571b999be35d851474814848 | 482e4c0b2834f36e54697d7d759dbf369adf8628b5e14cf3aedc5fce9b8dfe29 |
| r9a16 | round9_holdout | 176×176 | 0..255 | 4665 | 1.2048 | 4023 | 1.0390 | +642 | 1.1596 | cand_larger | exact | 0.7555 | 1532 | 669c83a51b9985db4b9a7063f00abe2b556a7b79f629ceac35c1476fed94daab | e6d41271b355699d16674332b3c82882a3d553ccd1b19b4fa3b1e4ccf9407111 |
| r9a17 | round9_holdout | 50×50 | 0..255 | 1520 | 4.8640 | 1186 | 3.7952 | +334 | 1.2816 | cand_larger | exact | 4.5108 | 963 | 76352b4be64bb55deb020f0d076b0bf00ecd69d0a0b5fbe15d59d7dd24ffd3e0 | 6452b33a79069aa8f2dde3affb19122ffa81a246cd83cac06d666edb5f60a8d8 |
| r9a18 | round9_holdout | 150×150 | 0..255 | 836 | 0.2972 | 524 | 0.1863 | +312 | 1.5954 | cand_larger | exact | 0.2496 | 492 | b683a96ebbcd242663f16987582b8a8ab9a8030344fb76f6cfada582d3da012c | 19872db1c22f831ab3fe9f9764764a787abbf0e097e89f7aeddca6ad03cf1119 |
| r9a19 | round9_holdout | 72×72 | 0..255 | 2891 | 4.4614 | 2098 | 3.2377 | +793 | 1.3780 | cand_larger | exact | 2.6036 | 916 | fea0a2b6a60d62d3f2d6b8912099e22566ca5de7c3e0281bbf314f65baf1152e | 6025c664728be00a8836f29c1301eb4b6f2543164f9edfbc48cf4ba2146a8f41 |
| r9a20 | round9_holdout | 1536×1536 | 0..255 | 796363 | 2.7003 | 1038315 | 3.5208 | -241952 | 0.7670 | cand_smaller | exact | 0.7124 | 354992 | 7292747589874427bb29b00921586f738ccdbe1775a21078410e7875ebca52a2 | 9f249237d2b97dc0b9458ec5c5881fd38f57118a47b3f7a25717bf08e2556969 |
| r9a21 | round9_holdout | 1536×1536 | 0..255 | 724925 | 2.4581 | 1020501 | 3.4604 | -295576 | 0.7104 | cand_smaller | exact | 0.4404 | 233936 | c15e544293294dff43590e7ad539c10a679b59bbea759ef4449e5a593986871c | c1bfc0ba07549637ccb4564342bc653f296163757d3f4207ae3119f19718b03b |
| r9a22 | round9_holdout | 1536×1536 | 0..255 | 1174446 | 3.9824 | 1521217 | 5.1582 | -346771 | 0.7720 | cand_smaller | exact | 1.2379 | 595739 | 45a05b8f16aa68bccf3f7ce5c68e6679f708bc7c24b19f6450cdd538ae8a8dbf | 8aac42636fe9c4783616b88f9e10dba856380ceb9863f035763d74a71a0af01e |
| r9a23 | round9_holdout | 2480×1200 | 0..255 | 85571 | 0.2300 | 106537 | 0.2864 | -20966 | 0.8032 | cand_smaller | exact | 0.0527 | 25953 | 91f2f8d28a9bd1bf7705b191b3f88abf447074d43482265dc4202e6b41a9a91a | 7c1a313a0d7670ed96e05964e574bbf3469e6979ce871ff6b3ebbbc97e58b062 |
| r9a24 | round9_holdout | 2480×1200 | 0..255 | 93745 | 0.2520 | 126400 | 0.3398 | -32655 | 0.7417 | cand_smaller | exact | 0.0419 | 26779 | d0e7a10c8822621f3ddbce453200bcf9644fb0a2d3092eea258b754f3bbb1d0c | 72c5784a44fa122c1b9932d467105b827f53a8732a2ed20d0a422b6245fa4a2d |
| r9a25 | round9_holdout | 1208×1224 | 0..255 | 206364 | 1.1165 | 201684 | 1.0912 | +4680 | 1.0232 | cand_larger | exact | 0.5358 | 89359 | 83698806f30d8d32eb73ab9b6a37391711548ee10ebd8177fd8b6f85b4da5d2f | d423f67edf0e6c519ea9f70247120abdcf973a9b2f83cce7115ed78d547480dc |
| r9a26 | round9_holdout | 1224×966 | 0..255 | 268101 | 1.8140 | 436924 | 2.9562 | -168823 | 0.6136 | cand_smaller | exact | 0.8671 | 224288 | 899ebcda859857e16eb92b7235938c5f90370a6bdf4d2e93436f94bccd34d362 | 66f4359e51a075614be2c432f5c29329cf17997381ef7af6fae5c9c6768cb0e6 |
