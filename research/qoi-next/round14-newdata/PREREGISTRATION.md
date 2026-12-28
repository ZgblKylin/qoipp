# round14-newdata 预注册（在读取任何本轮新候选的像素/alpha 统计之前冻结）

- 任务：第十四轮 Alpha 新素材补充（alpha14 / round14-newdata）。基线提交 c339740；工作树 feat-qoi-next。
- 写入范围：仅 `research/qoi-next/round14-newdata/` 与 ignored `bin/qoi-next-research/build-alpha14/`、`bin/qoi-next-research/round14-alpha/`。旧 148、round12/round13 数据、正式参考/规范/文档与其他代理目录只读；不 stage/commit。
- 本文件在任何新候选图片的像素/alpha 统计、任何 QOI/QOY/候选编码之前写定。候选本地路径、下载 URL、作者/许可明细只写入 ignored 清单；tracked 只写匿名结果。

## 1. 排除规则（全部只作排除，绝不进入本轮统计）

1. **旧集**：旧 148（旧 45 + 第十轮 74 + 第十一轮 25 + 第十二轮 4）与 round13 的 BearSheet（r13n00）全部排除，包括其 source SHA、四布局 raw SHA、源路径/父目录（本机可见时）。
2. **旧同族/备选**：round12 同族 5 个、round13 同族 16 个（Qt 小熊系列/分层件/标题等）、round12 已排除的聊天教程头像、Qt 秋叶/ducky/skia、行星环/云等目录族全部排除；既有来源软件池（Qt、MATLAB、Office、WSL/MSYS2、Windows 壁纸、OpenTTD、round13 新软件根、AppData 程序、已扫描公开 GitHub 仓库 DeepSearch/Pelican/iperf）不再作为本轮来源，也不接受其任何族内变体。
3. **源/ raw 去重**：任何新候选的源 SHA-256 或四种 raw SHA-256 命中历史并集禁配集即排除；同一 source SHA 的多副本只计 1 项；同直接父目录/同系列/同角色/同作者同套素材/改色/裁剪/重采样/合成变体视为同族，每族最多 1 项。
4. **来源边界**：不读取私人用户目录（Documents/Pictures/Desktop/Downloads、聊天/AI 角色卡/酒馆数据、个人博客）；不拆包商业游戏/商业应用归档；不联网抓取需登录/付费/来源不明内容；不使用 AI 生成图、程序化渲染图、矢量图、训练标签/掩码、软件 UI/图标/logo/截图、表情/小图标/精灵表（sprite sheet）冒充单幅立绘。仅使用明确自由许可（CC0/Public Domain/CC-BY/CC-BY-SA/OGA-BY/GPL 兼容）来源。
5. **本地新根**：只扫描本轮预注册且此前未扫描的公开代码检出/软件随附资源；私人、AI 角色、商业游戏、qoipp 自身、DSH 自身与其插件一律不纳入。具体本机路径仅保存 ignored `inventory_specs.json`。
6. **限制**：仅 PNG（Pillow 实开为 PNG）；`16 ≤ width,height ≤ 8192`，`4,096 ≤ pixels ≤ 16,777,216`，源文件 `≤ 25,000,000 B`；`alpha_min < 255` 且 `alpha_unique > 1`；直通 RGBA（不预乘、不去透明 RGB、不做 ICC/色彩变换、不重采样）；必须保留 alpha=0 像素的隐藏 RGB 与全分辨率 A。

## 2. 类别定义（唯一主类别，按来源语义判定，不按编码结果）

1. `natural_cutout`：真实摄影的自然/现实主体（水果、食物、动物、植物、物件、人物等）经合法透明背景抠图；透明背景逐像素 alpha 变化，不是仅圆角/边缘抗锯齿的头像/图标。软件随附或公开自由许可的实拍对象抠图均可。
2. `original_character_artwork`：明确公开、自由许可的**单幅独立原创角色立绘/角色透明图**（可辨识角色形象，非图标化，非精灵表/多角色图集，非商业游戏拆包，非 AI，非改色/换装/同源变体）。来自 OpenGameArt 等公开开放美术仓库或开源项目随附的独立角色插画；仅接受单角色、非标志性的透明 PNG。
3. `texture_material`：真实摄影/扫描的材质或半透明前景贴图（叶片/羽毛/布料/纸张/木纹/自然颗粒等），PNG alpha 实际逐像素变化且确实表达透明度；不接受程序化/渲染/AI 纹理、PBR 通道/数据遮罩。
4. 其余一律 `excluded`（UI、图标、logo、截图、绘图/矢量、渲染图、地图、数据遮罩、AI、商业游戏资源、来源不明等）。

## 3. 预注册来源

### 3.1 公开网络（只取自由许可原图）

- **Wikimedia Commons API**（`commons.wikimedia.org/w/api.php`）：类别/搜索限定 PNG、自由许可（CC0、Public Domain、CC-BY、CC-BY-SA）；重点类别名（本轮预注册）：
  - `Fruits on transparent background`、`Food on transparent background`、`Animals on transparent background`（含其子类别中同一语义的透明背景抠图）；
  - 用 Commons 搜索/类别 API 检索 `objects on transparent background`、`people on transparent background`、`plants on transparent background`、`flowers on transparent background`、`characters on transparent background`、`texture on transparent background` 等同义类别与文件。
  - 对每个候选读取 API 的源文件尺寸/字节数/MIME/license 元数据；只下载源 PNG，记录源页面标题、作者、许可（规范化标签）于 ignored。元数据不满足自由许可/PNG/尺寸者不下载或不计。
- **OpenGameArt.org**：仅公开内容页中明确 CC0/CC-BY/CC-BY-SA/OGA-BY 许可的透明 PNG；限定单幅角色立绘/角色透明图（非 sprite sheet、非图标、非多角色拼图）与透明前景材质（如叶片/羽毛/布料照片）；排除商业游戏拆包、AI、NSFW、同族多帧；下载有界（≤ 30 个候选页附件）。
- 不联网抓取其他站点（不搜图库聚合站、不登录、不绕许可）。

### 3.2 本机新根（只读、有界）

- 此前未扫描的公开代码检出（仅 tracked 图片，不读用户数据/聊天/角色卡/私人仓库）与本机已安装软件中此前未扫描的随附资源（媒体播放器安装目录随附皮肤/图标等；只读安装资源，不读用户媒体库）。
- 具体根路径与文件数只记 ignored；如某根实际不存在或 0 张 alpha-capable PNG，按负结果记录。

## 4. 数量上限与冻结

- 预注册上限：`natural_cutout` 8 项、`original_character_artwork` 4 项、`texture_material` 4 项，总计 ≤ 16 项；每族最多 1 项。
- 候选处理顺序：先按来源顺序（Commons 类别/搜索 → OpenGameArt → 本机新根）与元数据筛选，再按类别优先级 `natural_cutout → original_character_artwork → texture_material`；同类内按源 SHA-256 字典序，截到上限。**在冻结前不运行任何 QOI/QOY/候选编码器，也不按编码结果挑选或删项。**
- 冻结后写出 ignored `selection_frozen.json`（源路径/URL/许可/族）与 tracked 匿名 `r14n_selection_anonymous.csv`；冻结后按预注册生成四种 raw（rgba32/i420/alpha/yuva420p，保留隐藏 RGB 与全分辨率 A）。
- 若某类别为 0 或不足：如实记录搜索范围、候选/排除统计与负向证据，不用旧图、不透明照片、AI/合成图补齐。

## 5. 实际编码与验收（冻结后执行）

- 对每项新素材实际运行：QOI RGBA32（`third_party/qoi.h` channels=4，完整头尾）、QOY4（`third_party/qoy.h` YCbCr420A channels=4，完整头尾并回写四平面）、合并候选 RGBA 0x24（copy799+geom13 合并头，SHA c514d0…，整图 CLI）与 YUVA 0x15（同合并头，ROW_RUN+四平面 gap8）。全部实际落盘、回环到原 raw、记录字节与流 SHA。
- 报告逐项与分组结果；新素材集单列，不与旧 148/旧失败项混算。若新项出现对 QOI 或 QOY4 的严格失败，纳入第十四轮“全部 Alpha 失败项”联合拆解并标注来源为新素材。
- 构建/编码工具在 WSL 编译运行；raw/原始 PNG/码流/编译物只存 ignored `bin/qoi-next-research/build-alpha14/`；tracked 只留匿名元数据、SHA、结果与脚本；不写本机绝对路径，不分发原始位图。
