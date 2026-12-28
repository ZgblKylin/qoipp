# QOI Next 第十三轮：独立 Alpha 素材追加盘点与实测（round13-newdata / newdata13）

- 任务：共享任务 `task-74`；Timeline `tree-0d5c83f0c4888f01`，`tasks=newdata13`；负责人 `newdata13`。
- 工作目录：分支 `feat-qoi-next`，用户已提交 `20f0cec`（起始工作树干净）。
- 写入范围：仅 `research/qoi-next/round13-newdata/` 与 ignored `bin/qoi-next-research/build-round13-newdata/`。旧目录（c99ref12、round12-newdata、review-rate*、旧 build 等）只读；未修改其他 scope；未 `git add/commit/stage`。
- **口径**：本报告所有字节、差值、节省率均来自 **实际落盘完整码流文件** 与 **实际回环**；没有估算列，没有性能/SIMD/CUDA/流式结论。原计划只覆盖当前四布局（RGB24/RGBA32/I420/YUVA420P）；4:4:4、4:2:2 未实现。

## 摘要（先读边界）

- **Lead 本轮口径**：唯一合格新候选 `BearSheet.png`（Qt 原创卡通熊多姿势角色图集，1024×2048）纳入本轮 **1 项**新增素材，类别 `original_character_artwork`，**形式明确为 `character_sheet`（角色插画图集/多姿势）**；不得称其为单幅全身立绘，也不拆分姿势计多项。**“单幅独立全身立绘”仍为 0**；自然人物/场景透明抠图新增 **0**；一般陆地/织物/木纹等材质透明贴图新增 **0**。
- **实际结果（完整码流，单件）**：QOI RGBA32 **287,187 B** → RGBA11 0x24 **245,266 B**，实际少 **41,921 B = 14.5971%**，**1 胜 / 0 平 / 0 负**；QOY4 **228,958 B** → YUVA11 0x15 **262,061 B**，实际多 **33,103 B = -14.4581%**，**0 胜 / 0 平 / 1 负**。YUVA 在这件角色图集上是**实际负**；这只是一个 `character_sheet` 单件，不是自然透明总体或立绘总体结论。
- **来源与隔离**：选中源 SHA-256 `7023f32c…` 不在旧 148（旧 45 + 第十轮 74 + 第十一轮 25 + 第十二轮 4）及 round12 同族备选的源 SHA/路径/父目录/历史 raw 禁配集；四项 raw SHA 也均不命中。选中文件有 **4 个逐字节相同副本**（Qt 5.15.2/6.12.0 源码包与 Examples 安装包，SHA 相同），只计 1 项；Qt 小熊系列另有 **16 个不同源 SHA 的同族变体**（姿势条/分层件/标题/UI 效果）全部排除，不拆分、不凑数。
- **验证**：4 个 raw 重读 SHA/大小全部正确；源 SHA 禁配=0、路径历史=0、父目录历史=0、四布局 raw SHA 历史禁配=0、跨项重复=0；**隐藏透明 RGB**：源中 1,850,961 个 alpha=0 像素的 RGB 全为 0（unique=1），直通后保持为 0，无丢失/预乘/去透明化；QOI、QOY4（含 layout 回写）、RGBA11 0x24、YUVA11 0x15 均实际回环通过，RGBA flags=0x24、YUVA flags=0x15。
- **盘点规模**：本轮 11 个来源池（round12 合法根增量复核 + 新软件根）合计列出 **197,153** 张图片（包含同一源在 Qt 多版本/多副本等重复，不是全盘普查）；筛出 alpha-capable PNG **118,421**；尺寸/族/类别预筛后 Pillow 实开 **31,286**，其中 alpha 恒定 **5,461**、异常 **4**、alpha 实际变化且尺寸合格 **25,821 条记录 / 12,714 个唯一源 SHA**；语义复核后仅 **1 个唯一源资产**入选、**16 个**同族变体排除，其余 **12,697 个**唯一源均属 UI/图标/文档/测试/示例游戏/渲染图/不透明或非 PNG 照片等。负向证据见 §4。

## 1. Lead 口径、预注册类别与实际分类的关系

- 预注册类别 `original_character_artwork` 原文为“明确公开/软件随附来源的独立原创角色立绘/原画。须是可辨识角色形象的非图标化插画（可含角色吉祥物插画，但排除仅 logo/图标/徽标/表情/小尺寸图标）；非商业游戏拆包、非改色/换装/同源复制变体、非 AI 生成、非私人角色卡。” 预注册还排除了软件 UI/图标/logo/截图、手绘/矢量渲染的一般装饰插图等。
- 实查到的 Qt 示例资源 `BearSheet.png` 是 **原创卡通小熊角色的多姿势插画图集/精灵表**（二十余个姿态/帧排列在一张透明画布上，含完整角色、彩虹伞与姿态变化），不是单幅全身立绘，也不是软件 UI/图标/logo/截图或通用装饰插图。该目录同时含渲染扬声器帧表 `speaker.png`（已按“3D 渲染帧表”排除）与其它示例图标，均未与它作为同一张画的内容拆分。
- 依据 Lead 明确口径：**将其纳入本轮 1 项新增素材，分类仍记 `original_character_artwork`，但所有 CSV/JSON 增加 `form=character_sheet`，报告中明确标注“角色插画图集/多姿势”，并由 lead 口径决定不拆姿势计多项。** 因此：
  - 计入的“新增独立 Alpha 素材（角色图集/多姿势）” = **1 项 / 1 族**；
  - “单幅独立全身立绘” = **0 项**（严格缺口仍保留）；
  - 该件不进入任何“自然透明总体”或“立绘总体”的推断，只作为独立软件随附角色图集样本。
- 这一关系已写入 `r13_inventory_summary.json.prereg_category_vs_actual_form_note` 与 `r13_results_summary.json.artwork_form`；如后续口径改为只认单幅立绘，则本轮新增计数应为 0（数据文件已保留可复核的 `form=character_sheet` 字段）。

## 2. 来源、许可、匿名化与族隔离

- **来源语义**：Qt 5.15.2 / 6.12.0 开源源码包及其 Examples 安装包随附的 `examples/quick/imageelements` 示例资源（相对路径匿名化，不在 tracked 写本机绝对路径/用户名/盘符）。该示例 `main.cpp` 头部为 `Copyright (C) 2017 The Qt Company Ltd.`，以 **BSD-3-Clause** 示例许可随 Qt 源码分发；未在该目录发现该 PNG 的单独 `qt_attribution.json`/署名文件。Qt 源码根另带 LGPLv3/GPLv3/GPLv2/FDL 等许可文本。**本轮只做本地研究统计，不再分发原始位图；未联网获取。**
- **匿名化**：tracked 仅记匿名 ID、族名、源 SHA、尺寸、alpha 统计、form 与 raw SHA；完整本地路径只在 ignored `selection_frozen.json`、`newdata_manifest.json`、`inventory_candidates.json`。报告中的 Qt 路径以示例相对目录描述，不写本机用户目录或盘符绝对路径。
- **同字节副本**：同一 SHA-256 的 `BearSheet.png` 在 Qt 5.15.2 源码包、Qt 6.12.0 源码包、Qt 5.15.2 Examples、Qt 6.12.0 Examples 中为 **4 个逐字节相同副本**；按预注册取路径字典序最小副本作 canonical（仅 ignored 记录），tracked 只保留 `copies=4` 与源 SHA，只计 1 项。
- **同族 16 个变体排除**（匿名清单 `r13_same_family_excluded.csv`）：`Bear0/Bear1/Bear2/Bear3/BearB`（多姿势条/单熊）、`bear_tiles`（图块条）、`bear_black/brown/polar`、`bear_eyes_blue/brown/green`、`bear_fur_gray/orange/pink`（动画分层件）、`title`（bearwhack 示例标题图，含 UI 文字/效果）等共 **16 个不同源 SHA**（各含 2–5 个逐字节副本）；它们与选中项属同一角色/系列、分层件或示例 UI 效果，既非独立来源族，也不是独立完整作品，全部排除。未把图集中的每个姿态拆成多项；其他 Qt “小熊”动画测试件同样归入同族，不计入新增。
- **round12 同族/旧族路径闸**：`realLeaf1..4` 的 `examples/quick/particles/{images,affectors/images}`、`yellow_rose/ducky` 的 `skia/resources/images`、`earthcloud/saturnring` 的 `planets-qml/images/solarsystemscope`、`uranusring` 的 `planets-qml/images/nasa`、`chattutorial` 及 `einstein.png`（含 Einstein/Hemingway 头像族）在 header 阶段按族路径正则先排除；Qt 池因此排除 **205** 个 alpha-capable 候选。旧 148 与 round12 4 项另按源 SHA/路径/父目录/raw SHA 逐项排除（见 §3）。

## 3. 旧 148 与 round12 同族排除清单

- 旧 148 构成：旧 45（alpha9 的 `legacy15` 15 + `round8_alpha` 3 + `round9_holdout` 27）+ 第十轮 74 + 第十一轮 25 + 第十二轮 4 = **148**；另有 round12 同族备选 5（3 个秋叶、ducky、earthcloud）只作排除。
- 本轮 `build_exclusions.py` 合并旧 manifest/CSV、round11/round12 选择与 raw 记录，并显式加入 round12 同族 5 个 SHA 与族路径正则，得到：**源 SHA 350、源路径 253、源父目录 87、历史 raw SHA 1,295、并集禁配 SHA 1,645**（round12 对应为 341/249/83/1,275/1,616，本轮增加 round12 4 项及同族等）。tracked 结果只列计数和正则，不列本地路径。
- 选中项复核（`r13_validation.json`）：源 SHA 在并集禁配=0；源路径在历史=0；源父目录在历史=0；四布局 raw SHA 在历史禁配各=0；跨项 raw 重复各=0。源 SHA `7023f32ce5b5b224578a1be7c668dbfe83d0096e861afd0fbf1c39d4bcaf8553` 与 round12/旧集均不重合。

## 4. 本地盘点：范围、数量与缺口

### 4.1 来源池（只读；本地路径仅保存在 ignored）

| 来源池（匿名） | 列出图片 | PNG | alpha-capable(预筛前) | 尺寸/旧族预筛后进 Pillow | alpha 恒定 | alpha 变且尺寸合格(记录) | 唯一源 SHA(候选) | 入选 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Qt 5.15.2/6.12.0 安装+源码示例/文档重扫 | 42,238 | 37,982 | 27,285 | 11,881 | 1,866 | 10,011 | 3,791 | **1** |
| MATLAB R2018b toolboxes+examples 重扫 | 134,796 | 121,360 | 72,967 | 8,145 | 3,232 | 4,913 | 941 | 0 |
| Microsoft Office bundle 重扫 | 1,065 | 951 | 830 | 494 | 115 | 379 | 282 | 0 |
| WSL /usr/share 重扫 | 2,247 | 2,201 | 2,140 | 59 | 8 | 51 | 48 | 0 |
| MSYS2 /usr/share 重扫 | 34 | 34 | 20 | 2 | 0 | 2 | 2 | 0 |
| Windows 公共壁纸重扫 | 36 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| OpenTTD bundle 重扫 | 1 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |
| WSL 新软件（Python site-packages/Qt6 QML/Ruby gems/WSL drivers/usr-local/1panel） | 1,228 | 1,219 | 1,150 | 514 | 33 | 481 | 321 | 0 |
| Windows 新软件 bundle（RetroArch、Xpra、FileZilla、Gpg4win、CMake、Git、VS、CUDA、Android Studio、Windows Kits、Edge、Chrome、Firefox、Node、Docker 等） | 15,209 | 14,581 | 13,920 | 10,140 | 199 | 9,941 | 7,459 | 0 |
| AppData 已安装程序资源（uv CPython/tcl、uv 公开包缓存、Typora、Cherry Studio、其它 Programs） | 293 | 123 | 103 | 48 | 6 | 42 | 34 | 0 |
| 公开 GitHub 源码本地 tracked 图片（DeepSearch/Pelican/iperf） | 6 | 6 | 6 | 3 | 2 | 1 | 1 | 0 |
| **合计（根间有重复副本，非普查）** | **197,153** | **178,457** | **118,421** | **31,286** | **5,461** | **25,821** | **12,714(全局去重)** | **1** |

- 合计列出图片 197,153 张包含重复：Qt 多版本/多副本、MATLAB 手册/工具箱副本等；**不是** 197,153 个独立素材。旧/族/类别预筛在 Pillow 前剔除了尺寸不合格 **86,917**、旧族/round12 同族路径 **205**、类别排除（uv 缓存 `wc3files` 商业游戏数据）**13**。Pillow 实际打开 31,286 条，alpha 恒定 5,461、错误 4（Qt 不可解析/异常 PNG，保留为残余）、alpha 变化且尺寸合格 25,821 条记录；去重后 **12,714** 个唯一源 SHA。语义复核后入选 1、同族 16、其余 12,697 个唯一源排除。
- 尺寸预筛沿用预注册：PNG 实开为 PNG、直通 RGBA、`alpha_min < 255` 且 `alpha_unique > 1`、`16 ≤ side ≤ 8192`、`4,096 ≤ pixels ≤ 16,777,216`、源 ≤ 25,000,000 B。非 PNG（WebP/JPG/GIF 等）不计候选，只做负向核对。

### 4.2 缺口与负向证据（均实际查看/核验）

- **自然人物/场景透明抠图新增 = 0**：新根没有发现真实照片透明抠图。样张实证：
  - Qt `tiger.png` 为 RGBA 但 alpha 恒 **255**（`alpha_min=alpha_max=255`）→ 不满足 alpha 变化；同图在 Docs 的副本同排除。
  - Qt `speaker.png`（850×2040，alpha zero 50.9076%）为 **3D 渲染扬声器旋转帧表**，不是实拍照片 → 排除。
  - Qt Graphical Effects `butterfly.png` 为**矢量风格蝴蝶插画**，不是实拍照片 → 排除。
  - Qt `sub-attaq` 的船/爆炸/背景为示例游戏 2D 素材（非自然照片）→ 排除；`photosurface` 只有图标/文件夹 PNG，照片本身不透明/未入候选。
  - Qt `maroon` 的 `melee/mob/shooter/factory` 等为示例游戏单位/图块（多为 64×64 或 64 高条带）→ 非单幅角色立绘，作为示例游戏 UI 素材排除。
  - Android Studio `sampleData/backgrounds/scenic` 含 **20 张真实风景照**，但格式为 **WebP、非 PNG 且不透明**；`avatars` 为 16 个 XML 矢量 drawable → 不满足 PNG/alpha 预注册，不计。
  - MATLAB `toolbox/images/imdata` 自然样本仍为 RGB/L/P/1 不透明（round12 已查；本轮重扫无 alpha 变化入候选）；`RoboticArm.png` 等为 **Simulink/3D 渲染示意图**（alpha 变化但非自然照片）→ 排除。
  - Cherry Studio 的 25 张 `painting-templates` 预览为 WebP、AI 绘画模板 → 非 PNG 且按预注册 AI/模板排除。
- **一般材质透明贴图新增 = 0**：Qt3D `exampleresources/assets/textures` 的 **25 个 PNG 材质**（包括真实摄影/扫描质感的 American walnut、ceramic tiles brown tomato、gold leaf waste、brushed aluminium/copper 等 PBR basecolor/normal/metallic/roughness）**逐个实查 alpha 全部恒 255**，不满足“透明贴图 alpha 实际变化”；`WaterBottle_specularGlossiness.png` 的 alpha 是 PBR glossiness 通道（全部分段变化），不是透明背景材质；`alpha_gradient/opacitymap/rgba` 等为合成测试图/渐变 → 全部排除。没有找到纸张/布料/木纹等真实摄影透明贴图。
- **独立原创角色**：除选中的 `BearSheet` 族外：
  - Skia Nima `Robot.png`（512×1024，alpha zero 70.2147%、partial 6.329%）为**机器人角色贴图集：拆散的身体部件 + 火焰/子弹等效果**，不是完整单幅角色插图 → 排除（负向证据，不拆件计多项）。
  - Chromium offline `200-offline-sprite.png`（2446×130）为浏览器断网页像素恐龙/仙人掌 sprite → UI/游戏式软件素材，排除。
  - Qt `qtwebengine` 的 Chrome 现代头像 `avatar_*.png` 为 96×96 UI 头像，排除。
  - Qt `qtdoc` 的 `tiger.png` alpha 恒 255；Qt Maroon/SameGame/Sub-attaq 为示例游戏素材；均不计作独立角色立绘。
  - 其余 Qt 候选为按 UI/文档/测试/示例媒体归类的资源；round12 已核的书签/UI/渲染类不重复作为证据。
- 其余大量候选（RetroArch 9,375 条菜单图标/覆盖层/边框/shader 贴图/设备框、FileZilla/Xpra/IDE 图标、Office product logos/hero UI、WSL/Ruby/1Panel 图标、Typora 文档截图、uv 缓存 matplotlib 蓝色礼物盒渲染图等）均按预注册 `excluded` 类别排除；无自然透明/单幅立绘/透明材质混入。

### 4.3 方法边界

- 只读、无网络、未扫描私人/用户目录、未拆包商业游戏/商业应用归档；只做一轮有界盘点，不是全盘普查；非随机、非盲、非新留出。语义判定按来源/路径/名称/实看组合；未对所有 12,697 个被排除唯一源逐一目视（其中绝大多数为小图标/文档截图/测试图，按路径族与尺寸筛除），残余 4 个 Qt 异常 PNG 未解。

## 5. 冻结样本与实际 raw

- 选择在任何 QOI/QOY/候选编码器运行前冻结；`selection_frozen.json` 仅 ignored。ID 规则按类别优先级 + 源 SHA 字典序；本轮仅 `r13n00`。

| ID | 类别 | form | 匿名来源族 | 尺寸 | px | 源 PNG B | K_RGBA | K_RGB | alpha min/max/unique | alpha zero/full/partial % |
|---|---|---|---:|---:|---:|---:|---:|---|---|---|
| `r13n00` | `original_character_artwork` | `character_sheet` | `qt_bear_character_illustration_sheet` | 1024×2048 | 2,097,152 | 406,337 | 12,048 | 6,941 | 0 / 255 / 256 | 88.2607 / 10.6548 / 1.0845 |

- **隐藏 RGB**：alpha=0 像素共 **1,850,961** 个；其中非零 RGB 像素 **0** 个（unique RGB=1，即 (0,0,0)）。源透明像素 RGB 全零，直通 RGBA 保留原样；`alpha.raw`、`rgba32.raw` 中同样为 0；未做预乘/去透明 RGB/重采样。`r13_validation.json.hidden_rgb_preserved_all=true`。
- **实际 raw**（ignored `build-round13-newdata/raw/r13n00/`；大小/SHA 已写入 `r13_items.csv`）：
  - `rgba32.raw` 8,388,608 B，SHA-256 `7f9f19c60c41811376b3bd0b6fe36e4fc72c119cd57d2c25c5d51391164efded`
  - `i420.raw` 3,145,728 B，SHA-256 `4f79bfc751b3bb36e45abdf5085eea75b6ff82cbc2a2ac0022bd4aa1cb614b18`
  - `alpha.raw` 2,097,152 B，SHA-256 `1bb10d9427c85111b1132c95b678b43a9eab5dbf8077478104ff6c0f7ea60406`
  - `yuva420p.raw` 5,242,880 B，SHA-256 `acb7a7321c95414e52e6cd66f0675904c1bcfb4f69efa926afe251b4dc2c6d7b`
- **校验（`r13_validation.json`）**：`passed=true`，`total=1`，`raw_files=4`，`raw_bad=[]`；`source_sha_in_union_forbidden=0`；`source_path_in_historical=0`；`source_parent_in_historical=0`；`raw_sha_in_historical_count` 四布局均 0；`cross_item_raw_dups` 四布局均 0；`all_alpha_varying=true`。

## 6. 实际完整码流结果（逐项，非估算）

### 6.1 工具与协议

- 上游 QOI RGBA32：仓库 `third_party/qoi.h`（SHA-256 `34e75142624c2334…`）经只读 `research/qoi-next/round9-newdata/baseline_alpha.cpp`（SHA `8c1fd4b6a8f73bd9…`）+`benchmark/qoi_ref.cpp`（`96d4be43562b2eac…`），channels=4，完整头尾。QOY4：`benchmark/qoy_ref.c`（`90ceea0d0f49b241…`）+`qoypp_bench_image.cpp`（`554cf29728d38de0…`），YCbCr420A 完整头尾并回写四平面。WSL g++ `-O2 -std=c++14` / gcc `-O2 -std=c99` 编译至 ignored；实际流在 `build-round13-newdata/upstream_streams/`。
- 最终候选：只读 `research/qoi-next/c99ref12/qoi_next.h`（798 counted lines；SHA-256 `d8d2a97724bed62775ba1f0eaef21d774ea16f4607e8b00cb4cd72905bab84f0`，36,425 B）与 `qnref.c`（SHA `ab639c4770c3eb0496421e9b60de687a11174836d405ff3da62814a1fc69b044`，5,335 B）；本轮严格编译 `gcc -std=c99 -O2 -Wall -Wextra -Wpedantic -Wshadow -Werror -I…/c99ref12` 至 ignored `bin/qnref`（SHA `e916c9e9fed0df8169e8157fd4c82fd9144574ddc8dda669636b7d1a44497505`，38,360 B）。RGBA 执行 `encode rgba`（实际 header flags=**0x24**，第二表 b=8/256 槽）；YUVA 执行 `encode yuva`（实际 header flags=**0x15**，ROW_RUN + 四平面 gap8）。未修改任何参考源码。
- 完整码流实际文件：上游 `upstream_streams/r13n00_rgba32.qoi` 287,187 B、`r13n00_yuva420p.qoy` 228,958 B；候选 `candidate/rgba11_0x24/streams/r13n00.qnc` 245,266 B、`candidate/yuva11_0x15/streams/r13n00.qnc` 262,061 B。`tool_freeze.json` 记录 qnref 二进制/源与上游源码 SHA；所有结果来自实际文件，不是旧记录。

### 6.2 逐项实际字节与胜负

| ID | 类别 / form / 族 | px | QOI RGBA32 B | RGBA11 0x24 B | ΔB | RGBA 节省% | RGBA 胜/平/负 | QOY4 B | YUVA11 0x15 B | ΔB | YUVA 节省% | YUVA 胜/平/负 |
|---|---|---:|---:|---:|---:|---:|---|---:|---:|---:|---:|---|
| `r13n00` | `original_character_artwork` / `character_sheet` / Qt 小熊图集 | 2,097,152 | 287,187 | 245,266 | **-41,921** | **14.5971** | **胜** | 228,958 | 262,061 | **+33,103** | **-14.4581** | **负** |
| **合计** | 1 项 / 1 族 | **2,097,152** | **287,187** | **245,266** | **-41,921** | **14.5971** | **1/0/0** | **228,958** | **262,061** | **+33,103** | **-14.4581** | **0/0/1** |

- 实际 bpp（字节×8/px，来自实际流）：QOI 1.095531 → RGBA11 0x24 0.935616；QOY4 0.873405 → YUVA11 0x15 0.999683。
- 逐项流 SHA-256（实际文件）：QOI `30154615115da9fd2ed3147d87f9cc2b00eb987c19e0521e0e47e386b0dac9c4`；RGBA11 `52e9b180420ff1876d1371813b719c748b77a64e74fcc4576b99630a7a0d83e2`；QOY4 `af05fd7852e007bec3b667e8e161742b87df210be6d1a179b1f41f0ae006efdd`；YUVA11 `f827320fe90b81cc8a4670485e338349d0867747e7e06f7672a53b3741a34e92`。完整列在 `r13_candidates_actual.csv`。
- 分组（`r13_groups.csv`）：`original_character_artwork` 与唯一族 `qt_bear_character_illustration_sheet` 的字节/胜负与合计相同；没有多个类别可做跨类外推。
- **回环与头验证**：QOI 1/1、QOY4 1/1（含 `layout_roundtrip=1`）、RGBA11 0x24 1/1、YUVA11 0x15 1/1；逐项读回 `rgba32.raw`/`yuva420p.raw` 做字节精确比较通过；RGBA flags=0x24、YUVA flags=0x15。`r13_results_summary.json.all_roundtrips=true`、`flags_all_expected=true`。
- **解读边界**：这是单件软件随附原创角色图集（多姿势、平面色块为主、透明占比高）的实际结果；RGBA 胜而 YUVA 负只能说明该件，不得外推为“立绘/角色总体”或“自然透明总体”的胜率/节省率。YUVA 的 14.4581% 负值是本轮需要保留的实测事实，不能用估算或选择性删项掩盖。

## 7. 复现与产物

在仓库根/WSL：
```sh
python research/qoi-next/round13-newdata/build_exclusions.py
python research/qoi-next/round13-newdata/inventory_assets.py --stage headers
python research/qoi-next/round13-newdata/inventory_assets.py --stage full
python research/qoi-next/round13-newdata/select_freeze.py
python research/qoi-next/round13-newdata/build_newdata.py
wsl -e bash -c 'cd /mnt/<repo-root> && bash research/qoi-next/round13-newdata/run_upstream.sh'
wsl -e bash -c 'cd /mnt/<repo-root> && bash research/qoi-next/round13-newdata/run_candidates.sh'
python research/qoi-next/round13-newdata/summarize_actual.py
python research/qoi-next/round13-newdata/summarize_inventory.py
```
（`inventory_specs.json` 的本地根清单只存在 ignored；上述命令为复核记录，run 命令含本机 WSL 路径，仅说明用。）

- **tracked 脚本**：`build_exclusions.py`、`inventory_assets.py`、`select_freeze.py`、`build_newdata.py`、`run_upstream.sh`、`run_candidates.sh`、`summarize_actual.py`、`summarize_inventory.py`、`PREREGISTRATION.md`、`REPORT.md`（另有探索用 `analyze_paths.py`、`scan_character_names.py`，只读本地、输出匿名汇总；本地路径仅写 ignored）。
- **tracked 结果**：`results/r13_inventory_pools.csv`、`r13_inventory_summary.json`、`r13_selection_anonymous.csv`、`r13_same_family_excluded.csv`、`r13_items.csv`、`r13_validation.json`、`r13_candidates_actual.csv`、`r13_groups.csv`、`r13_results_summary.json`、`tool_freeze.json`。
- **ignored（含本地路径/原始图/raw/编译物/临时脚本/日志，不入 tracked）**：`bin/qoi-next-research/build-round13-newdata/{inventory_specs.json,inventory_headers.json,alpha_capable_paths.jsonl,inventory_candidates.json,exclusions.json,selection_frozen.json,newdata_manifest.json,newdata_items.tsv,newdata_anon.tsv,raw/,upstream_streams/,upstream_raw.csv,candidate/,bin/,build/,*.log,path_groups.json,classify_left.json,special.log,character_hits.log,names2.log,qt_examples.log,natural_terms.log}` 及一次性分析脚本。

## 8. 解释边界（不得写成总体结论）

1. 本轮只有 **1 项**新增素材、1 个来源族，且形式是 **character_sheet（多姿势角色图集）**，非单幅全身立绘、非自然照片、非材质贴图；不能外推角色立绘、自然透明、材质贴图或总体压缩率。
2. **自然人物/场景透明抠图新增 0**、**一般材质透明贴图新增 0**、**单幅独立全身立绘仍为 0**；这些是预注册来源与规则下的缺口，不是“全互联网/全机器不存在”。
3. 实际结果为：RGBA11 0x24 相对 QOI RGBA32 省 **14.5971%**（41,921 B），YUVA11 0x15 相对 QOY4 多 **14.4581%**（33,103 B）；均为单件实际完整码流，不能推广。本轮未做性能/SIMD/CUDA/流式结论，未新增解码操作码/压缩机制，未引入估算列。
4. 来源为 Qt 示例随附 PNG（BSD-3-Clause 示例代码头部；PNG 无单独 attribution）；仅本地研究统计，不再分发原始位图；未联网、未读取私人/用户媒体/商业游戏；未 stage/commit。
