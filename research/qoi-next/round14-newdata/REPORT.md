# QOI Next 第十四轮：独立 Alpha 新素材补充与逐流实测（round14-newdata / newdata14）

- 任务/归属：Timeline `tree-8b8163e81cc6c6a2`，`tasks=newdata14`，共享任务 `task-80`；分支 `feat-qoi-next`，基线 `c339740`。
- 写入范围：仅 `research/qoi-next/round14-newdata/` 与 ignored `bin/qoi-next-research/build-alpha14/newdata14/`（继续使用上一段中断留下的 ignored `build-alpha14/newdata/` 下载/元数据中间产物）。旧目录只读；未修改其他 scope；未 `git add/commit/stage`。
- 口径：下文所有字节均来自**实际落盘码流**与**实际解码回环**；没有估算列、没有速度/时机/SIMD/CUDA 结论。性能计时只归 perf14。
- 预注册：[`PREREGISTRATION.md`](PREREGISTRATION.md) 在读取任何新候选像素前写定；冻结前未运行任何 QOI/QOY/候选编码器，未按编码结果挑选或删项。

## 摘要（先读边界）

- **新素材：8 项 `natural_cutout`**，全部为 Wikimedia Commons 上自由许可的真实摄影透明抠图；另有 **1 项合格但被预注册 cap 截断**（按源 SHA-256 升序排在自然类第 9），保留在匿名筛查表中，不进入本轮字节汇总。
- **角色立绘：0 项完成验证**。Commons 元数据筛出 46 条角色提示候选，其中 8 条进入下载队列；因 Wikimedia 上传端限流（HTTP 429，`Retry-After: 600`）及有界截止时间，8 条均未下载，未做语义/alpha/编码判定。是**限流缺口**，不是“全部不合格”的结论。
- **材质 `texture_material`：0 项**。5 个纹理类别均无文件；纹理/羽毛搜索前 20 命中为数字插画、渲染/贴图、logo、书籍插图等，按规则排除；fabric 搜索在重试后仍不可用。
- **本机新根：0 项**。3 个公开 GitHub 检出的 tracked PNG 为 0；1 个已安装媒体播放器目录的 4 个 PNG 均为 UI 图标或尺寸过小。
- **实际编码（8 项合计）**：
  - QOI RGBA32 **34,642,328 B** → 合并候选 RGBA 0x24 **30,057,193 B**，实际少 **4,585,135 B = 13.2356%**，**8 胜 / 0 平 / 0 负**。
  - QOY4 **14,929,378 B** → 合并候选 YUVA 0x15 **13,168,203 B**，实际少 **1,761,175 B = 11.7967%**，**8 胜 / 0 平 / 0 负**。
  - QOY3（channels=3，I420）实际合计 **14,498,448 B**，仅记录实际字节，不与 RGBA 编码做大小比较。
  - 4 布局共 32 个 raw 全部重读校验；QOI/QOY4/QOY3/RGBA 0x24/YUVA 0x15 全部实际回环通过；header flags 分别 0x24、0x15；**无严格失败项**进入第十四轮 Alpha 失败集。
- **隔离**：选中源 SHA-256 全部不在历史并集禁配集（source SHA 命中 0）；四个布局的 raw SHA 历史禁配各 0；跨项 raw 重复各 0；源 SHA 8 个互异。
- **隐藏 RGB**：8 项合计 20,720,861 个 alpha=0 像素中 20,685,573 个 RGB 非零，隐藏 RGB 的 SHA/字节在源→`rgba32.raw`→解码 RGBA24 路径逐项保持一致；QOI 工具自校验解码 RGBA 与源 raw 逐字节相同。YUV 路径只用于 YUVA/QOY，不承担隐藏 RGB 还原声明。
- **不得外推**：这是按预注册规则、经有界网络与本地探针得到的**目的性小样本**，不是随机抽样；不能外推到全部透明图、角色立绘总体、自然透明总体或整体性能。

## 1. 来源、许可、下载与隔离

### 1.1 Wikimedia Commons 元数据与搜索（有界）

- 类别 API 查询 18 个预注册/同义类别，共列出 **938** 个文件标题，全部取得 imageinfo（尺寸、字节、MIME、SHA-1、extmetadata 许可/作者/分类）；按 PNG、16≤宽高≤8192、4,096≤像素≤16,777,216、源≤25,000,000 B 与自由许可（CC0/Public Domain/CC-BY/CC-BY-SA）过滤后 **741** 条（695 条仅自然提示、45 条仅角色提示、1 条两者兼具）。
- 类别文件数：Fruits on transparent background 8、Food on transparent background 245、Animals on transparent background 201、Objects on transparent background 0、Objects with transparent background 196、Food and beverages with transparent background 7、Plants with transparent background 64、Flowers with transparent background 9、People on transparent background 0、People with transparent background 159、Fictional characters on transparent background 57、Characters on transparent background 0、Cartoon characters on transparent background 0、Textures on transparent background 0、Textures with transparent background 0、Feathers on transparent background 0、Fabric on transparent background 0、Leaves on transparent background 0。
- 搜索 API：首轮 8 条查询遇到 `cirrussearch-too-busy-error`（原脚本未识别错误体而记为 0，不作数）；重试后 6/8 取得有效总命中：objects 25,291、people 26,354、flowers 4,341、characters 6,357、texture 1,585、feather 1,330；`plants on transparent background` 与 `fabric transparent background` 重试后仍不可用，记录为**不可用而非 0 命中**。重试命中的角色/纹理/羽毛前 20 标题做了标题级检查，未进入主候选池；自然搜索命中未用于补足，属于覆盖边界。
- 候选词法预筛后，下载队列共 **29** 个文件（21 个自然类含 1 个预存 PNG、8 个角色类）。实际取得 **9** 张源 PNG（其中 1 张是中断前已下载的灯具抠图，按 SHA-1 与元数据复核后复用；另 8 张新下载）。
- 其余 **20** 项未下载：1 项 HTTP 429、1 项重试中撞到有界截止、18 项在 429 限流后的截止检查中跳过。Wikimedia 上传端返回 `Retry-After: 600`，按 lead 要求不硬等。失败明细仅记 ignored。
- **OpenGameArt 直连**：在有界时间内未请求 OGA 内容页；Commons 元数据中有 OGA 来源素材，但本轮未下载/未验证，故不声称覆盖 OGA。

### 1.2 本机新根

- 3 个公开 GitHub 检出（仅 `git ls-files` 的 tracked PNG）：合计 **0** 张。
- 1 个已安装媒体播放器目录：4 个 PNG；两个 120×120 的 alpha 变化图属于 UI/图标资源（按类别定义排除），两个 48×48 低于 4,096 像素下限。
- 根路径、仓库 URL 与逐文件清单只写 ignored `local_newroot_inventory.json` / `local_newroot_specs.json`，tracked 只留计数。

### 1.3 许可与匿名化

- 选中 8 项许可分布：**CC BY-SA 4.0 ×3、CC BY-SA 3.0 ×2、CC BY-SA 3.0 it ×1、CC BY 4.0 ×1、Public domain ×1**。全部 9 张已下载图另有 1 张 CC BY 4.0（合格但因 cap 未选的 cand08），合计 CC BY-SA 4.0 ×4、CC BY-SA 3.0 ×2、CC BY-SA 3.0 it ×1、CC BY 4.0 ×2、Public domain ×1。
- 源页面标题、作者、下载 URL、许可原文与本地路径仅保存在 ignored `selection_frozen.json`、`commons_downloads.json`、`final_manifest.json`；tracked 只有匿名 ID、族、统计、SHA 与聚合许可计数。
- 隔离基线：`build_exclusions.py` 合并旧 148（旧 45 + 第十轮 74 + 第十一轮 25 + 第十二轮 4）、round13 BearSheet、同族备选与旧 manifest 哈希，得到 source SHA 125、并集禁配 SHA 1,690。冻结/编码后校验源 SHA 命中 0、32 个 raw 的历史禁配各 0。

## 2. 筛选、冻结与敏感性

- 9 张已下载 PNG 均 Pillow 实开为 PNG、尺寸与元数据一致、源文件 SHA-256 与记录一致；全部 `alpha_min=0`、`alpha_unique>1`，直接 RGBA 直通（不预乘、不去透明 RGB、不重采样）。按来源语义（真实摄影的完整主体透明抠图，非图标/圆角头像/矢量/渲染/AI/精灵表）9 项全部判为 `natural_cutout`。
- 冻结规则：同一类别内按源 SHA-256 字典序升序，截到预注册 cap（natural 8、character 4、texture 4、总 16）；每族最多 1。9 项源 SHA 互异，无重复族；按 SHA 升序取前 8 项分配 `r14n00..r14n07`。第 9 项（cand08）仍为合格，仅因 cap 未入选，记入匿名筛查表 `selection_note=capped_by_prereg_cap`。
- **族判定披露**：8 项中有 4 项来自同一位摄影师（不同食物主体、不同拍摄相机，独立来源页，未声明共同素材包），按“不同主题独立作品”视为 4 族。若审阅者按更严格的“同作者批量即同套”合并为 1 族，则合格数降为 6、选中数降为 6；本报告不采用该更严格解释，但将其作为敏感性记录。
- **二值 alpha 披露**：`r14n00`（PNG color type 2 + tRNS）与 `r14n05`（RGBA，alpha_unique=2）没有半透明像素（partial=0%），但具有完整主体的透明背景（alpha=0 占 56.8% / 44.9%），满足预注册门槛 `alpha_min<255 且 alpha_unique>1`，不是圆角头像/图标。若审阅者要求必须存在部分透明像素，则合格数降为 7，且被 cap 截断的第 9 项（cand08）会进入选择。

| ID | 族（匿名语义） | 宽×高 | 像素 | 源 PNG 字节 | 源 SHA-256（前16） | alpha min/max/unique | alpha 0/满/部分 % | 隐藏 RGB 非零像素 |
|---|---|---:|---:|---:|---|---:|---|---:|
| r14n00 | fruit_mango | 1899×1425 | 2,706,075 | 2,213,519 | `0403ff6cb0e26571` | 0/255/2 | 56.7584 / 43.2416 / 0.0000 | 1,535,926 |
| r14n01 | plant_basil | 1753×2567 | 4,499,951 | 5,232,444 | `2dc8435dcdb10a18` | 0/255/256 | 52.1033 / 47.1413 / 0.7554 | 2,344,624 |
| r14n02 | food_eggplant | 1811×1334 | 2,415,874 | 2,610,195 | `931def4bf81e6b14` | 0/255/256 | 30.5754 / 69.0767 / 0.3479 | 738,663 |
| r14n03 | object_lamp | 3500×3500 | 12,250,000 | 4,164,203 | `adb300a55b9b4ac9` | 0/255/256 | 73.6124 / 25.5444 / 0.8432 | 8,982,237 |
| r14n04 | food_egg | 2180×1619 | 3,529,420 | 3,524,817 | `cc9f522c07b07f3c` | 0/255/192 | 22.8719 / 76.5852 / 0.5429 | 807,246 |
| r14n05 | food_cheeseburger | 2700×1800 | 4,860,000 | 4,158,553 | `cff8d8ac543defb5` | 0/255/2 | 44.9033 / 55.0967 / 0.0000 | 2,182,302 |
| r14n06 | food_apricot_pie | 2001×2782 | 5,566,782 | 5,908,382 | `db2bdce776375248` | 0/255/256 | 45.2576 / 53.3960 / 1.3464 | 2,519,391 |
| r14n07 | food_avocado | 3025×1664 | 5,033,600 | 6,886,578 | `e1b398d993f1586c` | 0/255/190 | 31.2934 / 66.9901 / 1.7165 | 1,575,184 |

- 完整源 SHA-256、隐藏 RGB SHA-256、逐项 alpha 百分比见 [`results/r14n_selection_anonymous.csv`](results/r14n_selection_anonymous.csv) 与 [`results/r14n_items.csv`](results/r14n_items.csv)。
- 隐藏 RGB 合计：透明像素 20,720,861；其中非零 RGB 像素 20,685,573；透明像素中 unique RGB 颜色数按项求和 49,398（非全局去重；绝大多数来自灯具的 49,390 色），说明透明区并非全为 0。
- 4 布局 raw 合计：RGBA32 163,446,808 B、I420 61,300,356 B、A 40,861,702 B、YUVA420P 102,162,058 B；32 个文件重读 SHA/大小全部正确。

## 3. 实际编码验收

工具（只读复用，SHA-256 记录于 [`results/r14n_tool_hashes.json`](results/r14n_tool_hashes.json)）：合并头 `qoi_next.h` `c514d01a…`（等于预注册期望）；`qn14` `b53adead…`（copy799 选择 + geom13 合并头）；`qoi14` `3878c067…`；`qoy14` `e05eaad0…`；`third_party/qoi.h` `34e75142…`；`third_party/qoy.h` `be5bd322…`；`copy799/qnref.c` `ab639c47…`。QOI/QOY 完整头尾；QOY 工具在写流前做 native block 回读与 planar 回读校验；QOI 工具校验解码 RGBA 与源 raw 全等且 header channels=4/colorspace=0；`qn14` 流第 5 字节 flags 校验 0x24/0x15，并显式解码回 raw 做 SHA/字节比较。

| ID | QOI B | RGBA0x24 B | RGBA 节省 | QOY4 B | YUVA0x15 B | YUVA 节省 | QOY3 B |
|---|---:|---:|---:|---:|---:|---:|---:|
| r14n00 | 2,371,217 | 2,113,245 | 10.8793% | 967,438 | 901,908 | 6.7736% | 964,212 |
| r14n01 | 4,616,837 | 4,006,343 | 13.2232% | 2,032,882 | 1,883,241 | 7.3610% | 1,959,283 |
| r14n02 | 2,381,108 | 2,019,766 | 15.1754% | 1,058,473 | 937,024 | 11.4740% | 1,040,506 |
| r14n03 | 5,296,215 | 4,211,956 | 20.4723% | 2,245,955 | 1,816,447 | 19.1236% | 2,133,606 |
| r14n04 | 3,400,019 | 3,370,384 | 0.8716% | 1,519,592 | 1,220,958 | 19.6522% | 1,487,891 |
| r14n05 | 4,722,630 | 3,935,326 | 16.6709% | 1,873,701 | 1,707,395 | 8.8758% | 1,868,047 |
| r14n06 | 5,790,660 | 5,134,756 | 11.3269% | 2,625,529 | 2,354,701 | 10.3152% | 2,535,084 |
| r14n07 | 6,063,642 | 5,265,417 | 13.1641% | 2,605,808 | 2,346,529 | 9.9500% | 2,509,819 |
| **合计** | **34,642,328** | **30,057,193** | **13.2356%** | **14,929,378** | **13,168,203** | **11.7967%** | **14,498,448** |

- 逐项码流 SHA-256、flags、回环布尔与差值见 [`results/r14n_codecs.csv`](results/r14n_codecs.csv)；合计与胜负计数见 [`results/r14n_codec_summary.json`](results/r14n_codec_summary.json)。
- 8 项 x 4 布局 x 各编码路径全部实际回环；QOI/QOY 额外有工具内全等断言；`r14n00..07` 的 RGBA0x24 与 YUVA0x15 flags 均正确。
- 对所有项，QOI 与 RGBA0x24 严格更小（8/8）、QOY4 与 YUVA0x15 严格更小（8/8）；无新素材严格失败需要并入第十四轮失败项拆解。
- 二值 alpha 的 `r14n00`/`r14n05` 也通过了全部编码回环；其 alpha 特性已在第 2 节披露。

## 4. 负向证据与缺口

1. **角色立绘 0 项**：46 条角色提示元数据候选中，8 条队列候选未下载（429 与有界截止），没有完成任何像素复核或编码；不能据此断言角色立绘不合格。直接 OpenGameArt 内容页也未抓取。
2. **纹理 0 项**：5 个纹理类别查询均 0 文件；`texture`/`feather` 搜索前 20 标题中为渲染/数字插画（如需 Krita 绘制的 OpenTaxa 羽毛数字插画）、贴图/UV/日志/图标/标志/书籍插图等，按预注册“真实摄影/扫描材质”规则排除；`fabric` 搜索不可用。
3. **下载缺口**：29 个队列候选仅 9 个取回，20 个因上传端 429（`Retry-After: 600`）或截止未下载；未等待 600 秒重试。
4. **本机新根 0 项**：3 个公开 GitHub 检出 0 张 tracked PNG；1 个媒体播放器目录 4 张 UI 图标/过小。
5. **可比性边界**：样本仅 8 项自然类实拍抠图，非随机；不包含角色/材质新验证样本；不得用于外推总体或性能结论。

## 5. 产物与复现

- tracked 脚本（本目录）：`build_exclusions.py`、`collect_commons_meta.py`、`retry_commons_search.py`、`download_commons_candidates.py`、`probe_local_newroot.py`、`screen_candidates.py`、`freeze_selection.py`、`encode_selected.py`、`make_summary.py`；`fetch_commons.py` 为中断前旧脚本，保留未改（其搜索错误记录已被修订脚本取代）。
- tracked 结果：`results/r14n_selection_anonymous.csv`、`r14n_screened_anonymous.csv`、`r14n_items.csv`、`r14n_codecs.csv`、`r14n_codec_summary.json`、`r14n_validation.json`、`r14n_summary.json`、`r14n_tool_hashes.json`。
- ignored 产物：`bin/qoi-next-research/build-alpha14/newdata14/` 下 `screen_results.json`、`candidates_contact_sheet.png`、`semantic_review.json`、`selection_frozen.json`、`final_manifest.json`、`local_newroot_inventory.json`、`local_newroot_specs.json`、`candidate_titles.json`、`raw/`、`streams/`、`dec/`、`logs/`；`newdata/` 下 `commons_meta.json`、`commons_meta_rows.json`、`commons_downloads.json`、`commons_searches_retry.json`、`commons/`（9 张源 PNG）；以及 `build-alpha14/newdata_exclusions.json`、`build-alpha14/bin/` 工具。
- 复现顺序：公共元数据 →（搜索重试）→ 下载 → 筛查 → 语义复核与冻结 → 构建 raw/实际编码 → 汇总。所有网络/像素/编码产物只写 ignored；tracked 脚本不含本机绝对路径与源页面标题（下载队列与本地根在 ignored JSON 清单中）。
- 编码器为 WSL 下的 ELF 工具，Windows Python 通过 `wsl.exe` 调用并做路径映射；raw 由 Windows Python/Pillow/numpy 生成，公式与 round12/13 相同（BT.601 有限范围整数 + 奇边复制 + 2×2 盒式平均；straight alpha 全分辨率）。

## 6. 独立复核

- verify14 独立审计通过：239/239 项源/raw/隔离/码流/回环检查 + 13/13 项 REPORT/summary/tool-hash 检查，无阻塞问题。审计明细见 `research/qoi-next/round14-verify/REPORT.md` §7 与 `research/qoi-next/round14-verify/results/newdata_independent_audit.json`、`newdata_summary_report_audit.json`。
- 审计限制：QOI/QOY 码流仅做完整性哈希核对，未由 verify14 独立重编码；本目录的实际编码与回环证据仍由本轮工具日志/结果承担。
