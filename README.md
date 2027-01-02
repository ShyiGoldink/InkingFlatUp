# InkingFlatUp

InkingFlatUp 是由 Shyi Goldink 开发的 2D 游戏引擎。

## 核心机制

### 场景

场景是 InkingFlatUp 的渲染单位，每次渲染一个场景。

### UI 层

UI 层是场景中的一个层级，悬浮在最上层，分为动态 UI 组件和静态 UI 组件，并针对两者采用不同的优化方式。

### 场地（Field）

场地是游戏引擎的核心，位于 UI 层下方，可基于经、纬、地平线与视角模拟 2.5D 视角。

### CXXCSS

轻量级声明式 UI，搭配 Golden 可视化生成 UI 组件。

Golden 的资源库可从 TexturePacker 导出的图集 JSON（Hash / Array）+ 大图直接导入：大图登记为普通资源，
每个小图登记为子图条目（`atlasAssetId` + `atlasX/Y/W/H`，即 `InkingAssetEntry` 的图集字段）；
导入时强制关闭 Rotate（旋转）与 Trim（裁剪透明边），并在 `AssetLibrary.json` 校验层拦截自指与图集嵌套。

## 文字与图片层

拆自旧 `InkingText`，按"谁拥有哪张表"分四层（外加公共绘制段落）：

| 位置 | 职责 |
| --- | --- |
| `render/InkingTextTexture` | 文字入口：`PaintText`、`InkingMeasureText`、烘字比例上限、逐字形路径 |
| `render/InkingFont` | 按 fontAssetId 经 `ReadAssetData` 取字节建内存流并缓存字体句柄与流（TTF_OpenFontIO）、默认字体兜底 |
| `render/InkingGlyphAtlas` | 字形图集打包器与逐字形排版（纯计算，无 SDL） |
| `render/InkingImageSampling` | 位图解码、透明边渗色、尺寸探测、采样模式、`PaintImage`（`InkingImage` 名字让给业务组件） |
| `render/InkingTextureCache` | 通用纹理表 + 字节账本 + LRU 淘汰（键由调用方拼） |
| `render/InkingDraw` 的 `drawTextureTransformed` | 文字/字形共用的纹理变换绘制 |

接入要点：`inking_detail::BeginTextureFrame(renderer)` 已由 `InkingScene::Render` 在每帧 `BeginFrame` 之后自动调用，业务无需手动调用；销毁渲染器或切换渲染器前调 `inking_detail::ReleaseText()`（已接入 `InkingWindow`）。

资产读取：`InkingAssetManager::OpenAsset` 已私有化，外部按 id 拿独立文件数据字节统一用 `ReadAssetData(id)`（自动关流；图集子图条目会被拒绝）；条目结构可查 `GetAssetEntry(id, out)`。

图片桥接：图片渲染层用 `PaintImage` 画 `InkingImageBytes`；业务按 assetId 取图/画图统一走 `InkingLoadImageAsset(assetId)` / `InkingPaintImageByAssetId(renderer, assetId, ...)`——普通图与图集子图内部自动区分（子图共享图集页的字节缓存与纹理，`srcRect` 由桥接层填好），业务不感知 assetId 是否在图集里。inImage / 按钮画底图时 `tintColor` 用 `0xFFFFFFFF`（不透明原色）。

### 容量

- **字形图集**：一张 1024×1024 纹理，货架式打包，每格 = 字形位图 + 1px 间隔。
  单字号 20px 实测约 **1728 格**；格子随字号变大，40px 约 500 格、48px 约 360 格；
  多字号（正文/按钮/标题/小字）**分档吃格**，各档累计后才决定是否满。
- **满了会怎样**：不再往图集塞新字形，文字整体退回"一段文字一张纹理"，
  只报一次 WARN（`GlyphAtlasSnapshot().full` 可读）；画面正常，只是首帧耗时与纹理数上升。
- **逐字形路的既有代价**：每个字一次绘制调用；行高取单字 `"M"` 高度，
  与整段路的字体自带行距不同，同段多行文字在"满前/满后"可能行距略变。
- **整段纹理**：键 = 字体 + 设备字号 + 文本，颜色不进键；默认不进纹理表淘汰之外的上限。
- **图片**：键 = 名字 + 字节数，同一文件多处引用共用一张；采样模式进程级，不支持逐图混用。

### 后续优化方案（按顺位，本轮先不做）

1. **先量再调**：观察 `GlyphAtlasSnapshot().slots` 与 `full`（以及 `TextureCacheStatsSnapshot` 的
   `textureBytes`/`textureBytesPeak`/`textureEvictions`），有真实峰值再决定。
2. **缓存逐字排版**：逐字形路径每次绘制都对整段文字逐字 `TTF_GetStringSize` 重排；
   按（文本 + 字体 + 字号）缓存每字落点，收益通常大于扩容。
3. **图集扩容到 2048²**：格数 ×4，但 CPU surface + 纹理各 16 MB，常驻 +32 MB，
   需同步账本（`AddExternalTextureBytes` / `SetReservedTextureBytes` 已就位）。
4. **多图集或按字号档淘汰旧字形**：复杂度高一个量级，真需要时单开一轮。
5. **统一两条路的行高来源**：把逐字路的 `"M"` 行高与整段路的字体行距对齐，
   或由排版层统一给每行落点、绘制层不再自己算行高。

本轮有意不带：SVG 整套、公开纹理句柄钉住（`pins` / `AcquirePinnedTexture`）、
素材像素不足告警（依赖 `InkingImageScale`）、图片缓存键拼装缓冲等微优化。

### 文字组件（InkingText / InkingTexts）

- `InkingText`：字面量单行文字组件。`InkingTextData` 设 `text`、`fontSize`、`fontAssetId`（`0` = 默认字体霞鹜文楷）、`textColor`、对齐 `alignH/alignV`；固定宽高内居中/对齐显示，超宽裁在本组件矩形内，默认命中穿透。
- `InkingTexts`：多语言 Key 文字组件（`InkingTextsData` 设 `key`）。语言配置 `vector<InkingLanguageSpec>{{语言码, fontAssetId, jsonAssetId}, ...}` 由带 `languages` 的构造传给共享表 `InkingTextCatalog::Shared()`（或只配一次后其余组件用普通构造）；JSON 为扁平对象 `{"key":"译文"}`；切换用 `InkingTexts::SwitchSharedLanguage("en")`（同语言重读用 `ReloadSharedLanguage()`），重读 JSON 成功后所有组件下一帧自动更新。缺 key 或空译文显示 key 本身。

### 图片组件（InkingImage / InkingShapeImage）

- `InkingImage`：矩形图片组件。`InkingImageData` 设 `assetId`（`0` = 无图，按占位色填充）、`fit`（Fill/Contain/Cover，见 `InkingImageFit`）；换图入口只有 `SetAssetId`（相等早退、未注册/读取失败保留旧图、只标重绘脏），画不出图退回按占位色填充。图片是实体：默认挡点击（与 `InkingText` 的穿透语义相反），要穿透用基类 `SetHitPassThrough`。不暴露 tint（恒原色）。
- `InkingShapeImage`：任意形状图片组件，在矩形版之上挂 `InkingShapeAble`。`InkingShapeImageData` 多一份 `InkingShapeSpec shape`，绘制按形状 SDF 裁剪贴图、命中用 `InkingShapeContains` 精确判定、命中索引取 `InkingGetShapeBounds` AABB；`SetShape` 标重绘脏+命中脏。两版绘制/命中/赋值主体共用一份实现（`src/image/InkingImageCommon.h`）。本轮不做：帧动画、描边阴影、`SetImageBytes`、拖拽缩放。

### 按钮预制件（InkingButton）

- `InkingButton`（`prefab/InkingButton.h`）：开箱可用，也可作为派生基类。`InkingButtonData`（继承 `InkingImageData`）设 `text / fontSize / fontAssetId / textColor`、`shape`、`color`（纯色底/占位色）、`assetId / fit`（有图时画图，画不出退回 `color` 填充）。`color`、`textColor` 为 `0` 表示跟随当前主题三态色（`InkingConfig`：底色 Normal `SurfaceLow` / Hover `SurfaceHigh` / Pressed `Accent`，文字色 Normal、Hover `TextPrimary` / Pressed `TextOnAccent`），非 `0` 则固定此色。文字单行居中画在组件真实宽高内并裁在按钮框内；`SetText / SetTextColor / SetColor / SetFontSize / SetFontAssetId / SetImage / SetAssetId / SetFit / SetShape` 均相等早退、按需标重绘脏（`SetShape` 另标命中脏）。
- 状态与钩子：状态（`_hovered / _pressed / _state`）由 `InkingThreeStateAble` 持有并推进，`SetHovered / SetPressed / GetState / IsHovered / IsPressed` 为状态入口（优先级 按下 > 悬停 > 普通）。状态真正变化时先调 `onStateTransition()`（组件内部：拍/清滞回快照并标重绘脏，final），再按目标态调 `onStateNormal`（恢复默认态）/ `onStateHover`（进入悬停）/ `onStatePressed`（进入按下）之一；调时 `GetState()` 已是新态。默认外观由 `onRender` 按状态 + 主题实时取；要自定义外观（换图、改字色、Resize 等）就派生并重写这三个钩子，离开时在 `onStateNormal` 复位自己的字段。
- 点击语义：`press` 是键状态（按下/抬起成对，拖出/失焦等取消路径只有 `press(false)`），`click` 仅按下与抬起都落在本组件内才发。`onPointerPress` 只认主键并转 `SetPressed`，点击触发 `onClicked()` → `clickedEvent`（`SetClicked(handler)` 替换式订阅），`Activate()` 也可触发点击。
- 滞回与命中：普通态按当前几何（`shape` + 真实宽高）命中；进入悬停/按下时拍下当时几何作为快照（悬停↔按下之间不重拍，回普通态清空），悬停/按下期间 `HitTest` 按快照几何 + 当前位置判定——悬停中把按钮改小不会立刻出界回弹、改大也不会把新露出的区域立刻算进来。`GetHitEnvelope` 取当前几何与快照几何的并集。光标为 `Hand`，默认挡点击（`SetHitPassThrough` 可改）。

## 加入我们

联系邮箱：shyiwithqi@gmail.com

## 第三方资源许可
- 默认字体：霞鹜文楷 Lite（LXGW WenKai Lite），Copyright 2021-2026 LXGW、Copyright 2020 The Klee Project Authors。
- 许可证：SIL Open Font License, Version 1.1，全文见仓库根目录的 OFL-LXGWWenKaiLite.txt（发布二进制资源时请一并随附该许可文件）。
