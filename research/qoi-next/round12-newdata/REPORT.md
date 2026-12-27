# QOI Next 第十二轮：真正独立自然透明/贴图小样本留出（round12-newdata / newdata12）

- 任务：共享任务 `task-67`；Timeline `tree-12baf26830d48f66`，`tasks=newdata12`；负责人 `newdata12`。
- 工作目录：`E:\Git\qoipp\.agents\worktrees\feat-qoi-next`（WSL `/mnt/e/Git/qoipp/.agents/worktrees/feat-qoi-next`），分支 `feat-qoi-next`，用户已提交 `c7fd824`。
- 写入范围：仅 `research/qoi-next/round12-newdata/` 与 ignored `bin/qoi-next-research/build-round12-newdata/`。旧目录只读；未修改其他 agent scope；未 `git add/commit/stage`。
- **口径**：本报告所有字节、差值、节省率均来自 **实际完整码流文件** 和 **实际回环**；没有估算列，也没有性能/SIMD/CUDA/流式结论。原计划目前只覆盖四布局（RGB24/RGBA32/I420/YUVA420P），4:4:4、4:2:2 未实现。

## 摘要（先读边界）

- **本轮不再只有软件 UI**：从 Qt 开源随附资源中找到 **真实摄影透明抠图 2 个独立来源族**——一小片秋叶照片抠图、一幅带水珠的黄玫瑰照片抠图；另找到 **2 个独立来源族的真实天文贴图**——土星环、天王星环（有透明 alpha 的材质贴图）。四项均与旧 45+第十轮 74+第十一轮 25=**144 项设计集**的来源 SHA/路径/父目录及历史 raw SHA 无交集。
- **这是小样本，不是自然透明总体代表**：仅 **4 项 / 4 个来源族**、合计 **1,181,076 px**。其中 2 张 1024×512 天文贴图占 **1,048,576 px = 88.78%**，2 张自然照片抠图仅 **132,500 px = 11.22%**。没有找到自然风景/人物的完整背景抠图，也没有找到独立原创角色立绘或陆地材质（纸张/布料/木纹等）的透明照片；**不能外推“自然透明整体更优”**。
- **实际结果（完整码流）**：QOI RGBA32 合计 **2,343,840 B** → RGBA11 0x24 **1,456,066 B**，实际少 **887,774 B = 37.8769%**，**4 胜 / 0 平 / 0 负**；QOY4 合计 **887,706 B** → YUVA11 0x15 **699,393 B**，实际少 **188,313 B = 21.2134%**，**4 胜 / 0 平 / 0 负**。两项“4/4”只描述这 4 项小样本，不是总体胜率。
- **分类看**：`natural_cutout` 2 项（实拍秋叶、黄玫瑰）RGBA 省 **100,221 B (40.5572%)**、YUVA 省 **24,847 B (25.8041%)**；`texture_material` 2 项（土星环、天王星环天文贴图）RGBA 省 **787,553 B (37.5610%)**、YUVA 省 **163,466 B (20.6549%)**。占比主要被两张 1024×512 贴图驱动，不可按项数等权宣传。
- **验证**：16 个 raw 重读 SHA/大小全部正确；源 SHA/路径/父目录命中历史=0；四布局 raw SHA 命中历史=0；跨项 raw 重复=0；**透明区隐藏 RGB 原样保留**（全量 alpha=0 的 489,442 px 中 379,388 px 非零 RGB；四项隐藏 RGB 均不丢）；QOI 4/4、QOY4 4/4（含布局回写）、RGBA11 0x24 4/4、YUVA11 0x15 4/4 实际回环通过，RGBA flags 均 0x24、YUVA flags 均 0x15。

## 1. 预注册与旧设计集排除

- 规则在读取任何候选像素/alpha 前冻结于 `PREREGISTRATION.md`；本地根清单仅保存在 ignored `inventory_specs.json`。
- 旧 45（alpha9 的 `round9_holdout` 27 + `legacy15` 15 + `round8_alpha` 3）与第十轮 74（61 主组 + 13 补充组）合计 119，加第十一轮 `r11a00..r11a24` 25，总数 **144 项全部是设计集**，只进入排除集合，不进入本轮任何统计。
- 排除清单由 `build_exclusions.py` 从旧 manifest/CSV 及 round11 冻结选择构建：旧 45/74/25 分别为 45/74/25；并较保守地纳入更早历史/manifest 的源与 raw；实际载入并校验：源 SHA **341**、源路径 **249**、源父目录 **83**、历史 raw SHA **1275**、并集禁配 SHA **1616**。本报告/CSV 不含旧设计集码流或字节。
- 预注册类别（唯一主类别，按来源语义）：`natural_cutout`（真实拍摄自然/现实主体照片的透明抠图）、`original_character_artwork`（公开/软件随附的独立原创角色立绘）、`texture_material`（真实自然/摄影材质贴图，alpha 实际变化）。软件 UI/图标/logo/截图/地图瓦片/训练标签/渲染插图/合成图形/商业游戏拆包/私人目录一律排除。
- 透明 PNG 规则：Pillow 实开为 PNG；直通 RGBA 解码，不预乘/ICC/去透明 RGB/重采样；`alpha_min < 255` 且 `alpha_unique > 1`；`16 ≤ side ≤ 8192`、`4,096 ≤ pixels ≤ 16,777,216`、源 PNG ≤ 25,000,000 B。
- **来源族隔离**：同一直接父目录/同素材系列/同源副本（含 Qt 5.15.2、Qt 6.12.0、Examples、Docs 的逐字节相同副本）一律归一为同族；每族最多 1 项。本任务发现自然候选后、**任何编码器运行前**冻结规则：同族多项合格时，族代表取源 SHA-256 字典序最小者；同一源字节多副本时，取路径字典序最小副本作 canonical（仅本地 ignored 记录）。该 tie-break 已由 lead 确认。
- 未纳入：私人/个人图片、用户文档/下载/模型、聊天/角色卡/成人目录、Steam/商业游戏目录、系统私有包目录；未联网；未整盘扫描。仅盘点预注册的 10 个合法根（MATLAB R2018b 软件随附 toolboxes+examples；Qt 5.15.2/6.12 bundle；WSL `/usr/share`；Windows 公共壁纸/公共图片；MSYS2 share；Microsoft Office bundle；OpenTTD bundle；两个新安装 app；两个公开 GitHub mod tracked preview）。

## 2. 本地盘点：找到什么、缺什么

### 2.1 全量头部筛查 + 透明核验

- 头部扫描（只读 PNG 签名/IHDR/tRNS）共列入 **180,445** 个图片文件，其中 **162,531** 个 `.png`，**103,245** 个 PNG 具有 alpha 能力（color type 4/6 或 tRNS）。
- 对其全部做 Pillow 透明性核验（24 线程）：alpha 恒定/无透明像素 **10,995**；alpha 变化但尺寸/字节预注册不合格 **76,750**（主要是 ≤16 px 或小图标）；**尺寸合格且 alpha 变化 15,494 条记录**；6 个 Qt PNG Pillow 打不开（APNG/异常测试文件，单独作为未解残余排除）；无漏于统计。
- 15,494 条尺寸合格记录经源 SHA 去重为 **5,067 个唯一来源字节**（Qt 5/6/Examples/Docs 的副本很多）。按预注册尺寸/alpha 规则与人工语义复核后，语义合格资产去重后仅 **9 个唯一资产**（6 个自然照片抠图 + 3 个天文透明贴图），再按同目录/同族归一 -> **4 个独立族**入主表，另有 **5 个同族合格备选**不入主表；其余 **5,058** 个唯一来源属于软件 UI/图标/文档截图/渲染图/测试图/游戏预览等，全部排除。

| 来源池 | 列出图片 | PNG | alpha-capable PNG | alpha 恒定 | alpha 变但尺寸拒 | 尺寸合格 alpha 变(记录) | 唯一源 SHA | 入选 | 同族排除 | 说明 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| MATLAB R2018b toolboxes+examples | 134,796 | 121,360 | 72,967 | 8,386 | 59,668 | 4,913 | 941 | 0 | 0 | 图标、Simulink/app UI、文档/示例截图、地图 marker、渲染纹理等；无自然/立绘/照片透明；自然样本 `imdata` 36 个 PNG 全为 RGB/L/P/1 无 alpha |
| Qt 5.15.2/6.12 source bundle | 42,238 | 37,982 | 27,285 | 2,460 | 14,672 | 10,147 | 3,819 | **4** | **5** | 绝大多数 UI/图标/文档/测试/渲染插图；自然照片抠图与天文贴图见 §2.2 |
| WSL `/usr/share` | 2,247 | 2,201 | 2,140 | 8 | 2,081 | 51 | 48 | 0 | 0 | Arch 图标/doc 截图/Qt 文档 logo/架构图；无自然照片 |
| Microsoft Office bundle | 1,065 | 951 | 830 | 140 | 311 | 379 | 282 | 0 | 0 | Office 产品 logo、UI 图标、推广 UI 插图；无自然照片/立绘 |
| MSYS2 `/usr/share` | 34 | 34 | 20 | 0 | 18 | 2 | 2 | 0 | 0 | mintty 图标 |
| AppData 新安装 app（2 个） | 26 | 1 | 1 | 0 | 0 | 1 | 1 | 0 | 0 | 1 个 app notification icon（512×512） |
| 公开 GitHub mod AllPick | 1 | 1 | 1 | 1 | 0 | 0 | 0 | 0 | 0 | preview PNG alpha 恒定 |
| 公开 GitHub mod AllAttackPreview | 1 | 1 | 1 | 0 | 0 | 1 | 1 | 0 | 0 | 256×256 商业游戏 mod 预览，非原创/来源不适格 |
| Windows 公共壁纸/公共图片 | 36 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 36 个 JPEG，无 PNG/透明 |
| OpenTTD bundle | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 仅 BMP，无 PNG |
| **合计** | **180,445** | **162,531** | **103,245** | **10,995** | **76,750** | **15,494** | **5,067(全局去重)** | **4** | **5** | 逐池唯一 SHA 未跨池去重，和大于全局 5,067 |

- 表内 `尺寸合格 alpha 变` 按池唯一源 SHA 未在池间去重（Qt/WSL 等有相同文档图）；全局唯一为 5,067。`r12_inventory_pools.csv` 给出逐池数据。
- 负向探针（直接实查，不只靠路径）：MATLAB `toolbox/images/imdata` 36 个 PNG 模式全为 RGB/L/P/1，无 RGBA/tRNS；其中多张自然实拍样本（水果/洋葱/犬等）全部不透明；`visiondata` 的名片示例、`examples/images` 的两个螺旋体示例、`aerodemos/texture` 的玻璃示例虽为 RGBA color type 6，但直通 alpha 恒 **255**（`min=max=255`）；Windows 公共媒体 36 项全 JPEG 无 PNG；OpenTTD 只有 BMP。
- **残余**：6 个 Qt PNG 因 invalid APNG/Pillow 打不开未纳入语义复核；76,750 个 alpha 变化但被尺寸/字节规则排除的（多为小图标）未逐一语义阅读；未扫描私人/用户/商业游戏目录，也未联网寻找更多素材。这些是本盘点的边界。

### 2.2 真正独立的自然/贴图候选（语义复核）

**入选的 4 个来源族**（族名/匿名 ID 仅 tracked；本地路径/资产文件名仅保存在 ignored `selection_frozen.json`、`inventory_candidates.json`）：

| ID | 类别 | 来源族（anonymous） | 可见语义/来源 | 尺寸 | alpha 实测 |
|---|---|---|---|---|---|
| `r12n00` | `natural_cutout` | `qt_leaf_photo_cutouts` | 真实秋叶照片透明抠图，Qt 开源示例随附（5.15.2/6.12 同字节；同族另有 3 张秋叶变体未选） | 110×110 | min 0/max 255/unique 232；zero 62.0165%、partial 6.8182%、full 31.1653%；K_RGBA 6,310 |
| `r12n01` | `natural_cutout` | `qt_photographic_object_cutouts` | 带水珠的黄玫瑰真实照片抠图，Qt/Chromium 开源随附（同目录的小黄鸭照片同族未选） | 400×301 | min 0/max 255/unique 256；zero 52.0673%、partial 1.7118%、full 46.2209%；K_RGBA 49,469 |
| `r12n02` | `texture_material` | `qt3d_solarsystemscope_texture_maps` | 土星环透明天文贴图（Qt 3D planets 示例，Solar System Scope Texture Library；目录另有地球云图同族未选） | 1024×512 | min 0/max **204**/unique 205；zero 40.8861%、partial 59.1139%、full 0；K_RGBA 48,826 |
| `r12n03` | `texture_material` | `qt3d_nasa_uranus_ring` | 天王星环透明天文贴图（Qt 3D planets 示例，NASA/JPL Photojournal PIA00033） | 1024×512 | min 0/max **204**/unique 205；zero 39.0793%、partial 60.9207%、full 0；K_RGBA 69,100 |

- 许可/署名：`r12n02` 目录内 `qt_attribution.json` 明示 Solar System Scope Texture Library，**CC-BY-4.0**，版权 Copyright (c) 2010-2017 Solar System Scope；`license.txt` 说明环贴图由 reference rectangle 生成、云图由一张公开源云图制作（因此归 `texture_material`，不冒充直接摄影抠图）。`r12n03` 明示 NASA/JPL Photojournal PIA00033，**JPL Image Use Policy**，版权 Copyright (c) 1996 Jet Propulsion Laboratory。前两项来自 Qt 开源源码 bundle（Qt 示例/Chromium Skia 资源目录，同目录未见单独 asset attribution 文件；随附开源仓库来源，本轮仅作本地研究统计，不再分发原始位图）。
- **同族排除的 5 个合格备选**（均不与主表混合，不运行候选码流、不按结果挑选；SHA/尺寸/alpha 见 `r12_same_family_excluded.csv`）：3 张同目录其他秋叶照片、同目录小黄鸭照片、同目录地球云图。按同目录=同族预注册规则，它们不是独立族，不能拿来把样本数凑大。
- **边界排除**：Qt 聊天教程中的爱因斯坦/海明威历史照片是真实照片，但 alpha 仅出现在圆角/边缘（`alpha_min` 约 208–237、2–5 个 alpha 值、无全透明背景），且是 UI 聊天气泡头像，非透明抠图；按预注册 `natural_cutout` 定义不计入。Qt 里的蝴蝶、行星球、树、咖啡杯、云、月亮、纸边、烟雾/爆炸、PBR 贴图等经实看为插画/渲染图/程序化或效果图；Simulink 3D 随附的低分辨率树纹理为合成渲染图，不冒充自然照片。
- **没有找到**：独立原创角色立绘/原画、自然风景或人物的透明背景抠图、陆地材质（纸/布/木）的实拍透明贴图。`original_character_artwork` 本轮为 0 项；报告不把它写成“不存在于本机所有目录”，只写预注册来源范围内的结果。

## 3. 已冻结样本与实际 raw（全部直通，不预乘）

- 选择在任何 QOI/QOY/候选编码器运行前冻结；`selection_anonymous.csv` 保存匿名元数据，ignored `selection_frozen.json` 保存本地路径。ID 规则：类别优先级 `natural_cutout → original_character_artwork → texture_material`，同类别按源 SHA 排序，`r12n00..r12n03`。
- 每项写 4 个 raw 到 ignored `build-round12-newdata/raw/<id>/`：`rgba32.raw` = 直通 R,G,B,A（W×H×4）；`i420.raw` = 同 round10/9 的 BT.601 有限范围整数公式 + 奇边复制 + 2×2 盒式平均；`alpha.raw` = 全分辨率 straight A；`yuva420p.raw` = i420 + 全分辨率 A。raw 长度/布局：`r12n00` 48,400/18,150/12,100/30,250；`r12n01` 481,600/180,800/120,400/301,200；`r12n02` 2,097,152/786,432/524,288/1,310,720；`r12n03` 同 `r12n02`。完整 SHA 在 `r12_items.csv`。
- **隐藏 RGB 实证**：四项全部 alpha=0 的透明像素合计 **489,442 px**，其中 **379,388 px** 的隐藏 RGB 非零（各图 unique hidden RGB 1,763 / 3,827 / 836 / 240；全量逐图 `hidden_rgb_sha256` 在 `selection_anonymous.csv`）；rgba32 raw 与 `alpha.raw` 都由直通 RGBA 的同一字节切片生成，透明像素 RGB 未做归零/预乘/去透明化；重读验证 `hidden_rgb_preserved_all=true`。
- `r12_validation.json`：`passed=true`、`raw_files=16`、`raw_bad=[]`、源 SHA 在禁配集=0、源路径在历史=0、源父目录在历史=0、源 SHA/父目录各唯一 4、四布局 raw SHA 在历史禁配集各=0、四点布局跨项 raw 重复各=0、`all_alpha_varying=true`。

## 4. 实际完整码流结果（逐项，非估算）

### 4.1 工具与协议

- 上游 QOI RGBA32：仓库 `third_party/qoi.h` 参考实现（经只读复用的 `round9-newdata/baseline_alpha.cpp` / `benchmark/qoi_ref.cpp`，channels=4，完整头尾）。QOY4：`benchmark/qoy_ref.c` + `qoypp_bench_image.cpp` 的 YCbCr420A 参考实现（完整头尾，解码回 blocks 并回写四平面校验）。由 WSL g++ `-O2 -std=c++14` / gcc `-O2 -std=c99` 编译到 ignored 本轮 build；输入为上述 raw。
- 最终候选：只读冻结的 **review-rate11 简化 C99 参考实现** `qnref.c` + `qoi_next.h`（798 行同源 SHA `d8d2a977…`；`qnref.c` SHA `fec0b62a…`）；WSL gcc `-std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror` 编译到 ignored `bin/qnref`，未修改任何参考源码。RGBA 使用 `encode rgba`（实际流 header flags=0x24，第二表 b=8/256 槽）；YUVA 使用 `encode yuvar`（ROW_RUN + 四平面 gap8，header flags=0x15）。
- 实际流文件全部落盘 ignored：上游 `upstream_streams/` 8 条（4 QOI + 4 QOY4）；候选 `candidate/rgba11_0x24/streams/` 4 条、`candidate/yuva11_0x15/streams/` 4 条。CSV 的 stream SHA-256 是对实际文件计算；没有使用任何历史流的记录值。

### 4.2 逐项实际字节与胜负

| ID | 类别/来源族 | px | QOI RGBA32 B | RGBA11 0x24 B | ΔB | RGBA 节省% | RGBA 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB | YUVA 节省% | YUVA 胜/平/负 |
|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `r12n00` | natural_cutout / 秋叶照片 | 12,100 | 27,386 | 21,686 | -5,700 | 20.8136 | 胜 | 11,849 | 11,399 | -450 | 3.7978 | 胜 |
| `r12n01` | natural_cutout / 黄玫瑰照片 | 120,400 | 219,724 | 125,203 | -94,521 | 43.0181 | 胜 | 84,442 | 60,045 | -24,397 | 28.8920 | 胜 |
| `r12n02` | texture_material / 土星环天文贴图 | 524,288 | 1,231,682 | 658,561 | -573,121 | 46.5316 | 胜 | 461,000 | 352,615 | -108,385 | 23.5108 | 胜 |
| `r12n03` | texture_material / 天王星环天文贴图 | 524,288 | 865,048 | 650,616 | -214,432 | 24.7885 | 胜 | 330,415 | 275,334 | -55,081 | 16.6702 | 胜 |
| **合计** | 4 项/4 族 | **1,181,076** | **2,343,840** | **1,456,066** | **-887,774** | **37.8769** | **4/0/0** | **887,706** | **699,393** | **-188,313** | **21.2134** | **4/0/0** |

- 补充 bpp（字节×8/px，实际流）：QOI→RGBA11：`r12n00` 18.106446→14.337851，`r12n01` 14.599601→8.319136，`r12n02` 18.793976→10.048843，`r12n03` 13.199585→9.927612；QOY4→YUVA11：`r12n00` 7.834050→7.536529，`r12n01` 5.610764→3.989701，`r12n02` 7.034302→5.380478，`r12n03` 5.041733→4.201263。
- 两个自然照片抠图（r12n00/r12n01）的格式相对关系不同：RGBA 节省 20.81%/43.02%，YUVA 只节省 3.80%/28.89%。小秋叶的 YUVA 差值仅 450 B，属近零；四项都胜不表示今后自然透明总体 4/4。
- 两项天文贴图（r12n02/r12n03）是 1024×512、所有像素都带部分透明（alpha max=204、partial≈59–61%）的纹理图；其 alpha 分布与摄影抠图（二值/抗锯齿 alpha + 全不透明主体）不同，合并百分比被它们放大，必须分列阅读。

### 4.3 按类别与来源族汇总（实际完整码流）

| 类别 | 项 | px | QOI B | RGBA11 0x24 B | ΔB | RGBA 节省% | RGBA 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB | YUVA 节省% | YUVA 胜/平/负 |
|---|---:|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `natural_cutout` | 2 | 132,500 | 247,110 | 146,889 | -100,221 | **40.5572** | 2/0/0 | 96,291 | 71,444 | -24,847 | **25.8041** | 2/0/0 |
| `texture_material` | 2 | 1,048,576 | 2,096,730 | 1,309,177 | -787,553 | **37.5610** | 2/0/0 | 791,415 | 627,949 | -163,466 | **20.6549** | 2/0/0 |
| **合计** | **4** | **1,181,076** | **2,343,840** | **1,456,066** | **-887,774** | **37.8769** | **4/0/0** | **887,706** | **699,393** | **-188,313** | **21.2134** | **4/0/0** |

- 每族 1 项的逐族字节/胜负见 `r12_groups.csv`（family 行）与 `r12_candidates_actual.csv`；未做任何按结果删项。

### 4.4 实际回环与候选头验证

- 上游：QOI 4/4 回环、QOY4 4/4 回环、QOY4 布局回写 4/4（`r12_candidates_actual.csv` 的 `qoi_roundtrip`、`qoy4_roundtrip`、`qoy4_layout_roundtrip`）。
- 候选：RGBA11 0x24 4/4 实际 encode→decode raw 字节精确且 header flags=0x24；YUVA11 0x15 4/4 实际 encode→decode raw 字节精确且 header flags=0x15。四项均实际读回 `rgba32.raw`/`yuva420p.raw` 做字节比较通过；没有仅凭旧记录 SHA 判过。全表 `all_roundtrips=true`、`flags_all_expected=true`。
- 本轮 C99 `qnref` CLI 只有整图 encode/decode，未做流式分片/固定历史/workspace 测试（那是第十二轮 C++14 工程层另任务）；未新增 packed/hybrid，4:4:4/4:2:2 未实现；不写性能结论。

## 5. 复现与产物

从仓库根/WSL 根目录执行（所有写文件仅 `research/qoi-next/round12-newdata/` 与 ignored `bin/qoi-next-research/build-round12-newdata/`；不 stage）：

```sh
python3 research/qoi-next/round12-newdata/build_exclusions.py
python3 research/qoi-next/round12-newdata/inventory_assets.py --stage headers
python3 research/qoi-next/round12-newdata/inventory_assets.py --stage full
python3 research/qoi-next/round12-newdata/analyze_headers.py
python3 research/qoi-next/round12-newdata/summarize_candidates.py
python3 research/qoi-next/round12-newdata/select_freeze.py
python3 research/qoi-next/round12-newdata/build_newdata.py
bash research/qoi-next/round12-newdata/run_upstream.sh
bash research/qoi-next/round12-newdata/run_candidates.sh
python3 research/qoi-next/round12-newdata/summarize_actual.py
python3 research/qoi-next/round12-newdata/summarize_inventory.py
```

- tracked 脚本：`build_exclusions.py`、`inventory_assets.py`、`analyze_headers.py`、`summarize_candidates.py`、`select_freeze.py`、`build_newdata.py`、`run_upstream.sh`、`run_candidates.sh`、`summarize_actual.py`、`summarize_inventory.py`。
- tracked 结果：`results/r12_inventory_summary.json`（汇总/负向探针/排除计数）、`r12_inventory_pools.csv`（逐池盘点）、`r12_selection_anonymous.csv`（四项匿名元数据/K/隐藏 RGB）、`r12_same_family_excluded.csv`（5 个同族备选，匿名 SHA）、`r12_items.csv`（四项 raw 大小/SHA）、`r12_validation.json`、`r12_candidates_actual.csv`（逐项实际码流字节/SHA/胜负）、`r12_groups.csv`（类别/家族/合计）、`r12_results_summary.json`（机器可读汇总）、`tool_freeze.json`。
- ignored（含本地路径/原始流/编译物/临时文件，不入 tracked）：`bin/qoi-next-research/build-round12-newdata/{inventory_specs.json,inventory_headers.json,inventory_candidates.json,exclusions.json,selection_frozen.json,newdata_manifest.json,newdata_items.tsv,newdata_anon.tsv,raw/,upstream_streams/,upstream_raw.csv,candidate/,bin/,build/,*.log}`。本地路径/原文件名只在 ignored，tracked 仅匿名 ID/族标签/源 SHA。

## 6. 解释边界（不得写成总体结论）

1. **4 项、4 来源族、非随机、非盲总体留出**；只有 Qt 开源软件随附资源，不能代表互联网/用户自然照片、商业图库、原创立绘或全部贴图。
2. **自然透明照片仅 2 项且很小**（110×110、400×301；合计 132,500 px）：只说明真实秋叶/黄玫瑰抠图在这两个实际流上均胜；不能宣称自然透明总体 RGBA 省 40.56% 或 YUVA 省 25.80%。
3. **类别不均衡**：texture_material 2 项却是 88.78% 像素；总百分比由两项 1024×512 天文贴图主导；两项贴图是 CC-BY-4.0/NASA 的派生天文材质，不是直接实拍背景抠图，不等同自然摄影。
4. **没有找到原计划优先级的独立角色立绘**，也没有自然场景/人物透明抠图；无法回答立绘、普通自然照片、陆地材质贴图的表现。
5. 未跑旧 144 项或把旧结果拼进本轮；未改 C99/C++ 参考源码；未做 stage/commit；未写性能/内存/流式结论。
