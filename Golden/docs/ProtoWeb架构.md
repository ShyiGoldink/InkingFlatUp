# ProtoWeb 架构与扩展指南

`Golden/ProtoWeb` 是纯静态网页：无构建、无依赖，直接用 Chrome / Edge 打开
`Golden/ProtoWeb/index.html` 即可。页面用经典 `<script>`（非 ES Module）按固定顺序加载，
原因：本地 `file://` 打开时 ES Module 会被 CORS 拦截；因此每个 JS 文件通过 IIFE 暴露一个命名空间对象，
由 `app/app.js` 创建 `app` 上下文并装配各模块。

## 1. 目录规划

```text
ProtoWeb/
├─ index.html                  页面骨架、样式表引用、按依赖顺序加载所有脚本
├─ assets/
│  ├─ logo.png                 品牌图标（顶栏 .brand-mark 与 favicon，与 CXXCSS 默认图标同图）
│  └─ LXGWWenKaiLite-Regular.ttf  页面默认字体（与 CXXCSS 默认字体同文件）
├─ styles/                     仅样式；按下列顺序加载，等价于原单文件 style.css 的级联顺序
│  ├─ base.css                 字体、:root 设计令牌、reset、顶栏、按钮、布局、侧栏、预览卡
│  ├─ config.css               配置视图卡片/枚举/主题配色/尺寸/窗口/输出卡/欢迎页/错误页
│  ├─ responsive.css           外壳与配置视图的响应式断点
│  └─ asset.css                资源库视图（资源行、导入区、预览面板、窄屏断点）
├─ core/                       L0 纯逻辑层：无 DOM、无文件系统，Node 可直接 require
│  ├─ config-generator.js      InkingConfig.h 生成器        → 全局 InkingConfigGenerator
│  ├─ asset-generator.js       InkingAssetLibrary.cpp 生成器 → 全局 InkingAssetGenerator
│  ├─ project-document.js      CXXCSS 三份 JSON 文档协议     → 全局 CXXCSSProject
│  └─ atlas-parser.js          TexturePacker 图集 JSON 解析与校验 → 全局 InkingAtlasParser
├─ app/                        L1 浏览器层：在 core 之上按「模型 / 渲染 / 控制 / 外壳 / 会话」分工
│  ├─ util.js                  GoldenUtil：esc、临时 id、唯一命名、路径末级目录名、资源大小/图片判定
│  ├─ dom.js                   GoldenDom：固定元素引用表、toast、下载、剪贴板兜底
│  ├─ fs.js                    GoldenFS：File System Access 封装（句柄读写、列目录、候选文件）
│  ├─ config-model.js          GoldenConfigModel：InkingConfig 视图状态 ↔ 文档视图 / spec、错误路径映射
│  ├─ config-render.js         GoldenConfigRender：配置视图卡片 HTML 生成
│  ├─ config-controller.js     GoldenConfigView：配置视图挂载、校验刷新、局部同步、结构操作、字段事件
│  ├─ asset-model.js           GoldenAssetModel：资源库状态 ↔ 文档视图、错误路径映射、条目查询
│  ├─ asset-render.js          GoldenAssetRender：资源库列表卡与输出卡 HTML 生成
│  ├─ asset-preview.js         GoldenAssetPreview：查看资源的状态、文件读取、预览面板与 URL 回收
│  ├─ asset-controller.js      GoldenAssetView：资源库挂载、校验刷新、导入 / 备注 / 移除 / 查看
│  ├─ preview.js               GoldenPreview：C++ 高亮、字段行内错误、顶部错误条、预览面板渲染
│  ├─ shell.js                 GoldenShell：项目树、保存状态、输出路径/绑定状态、欢迎页、错误页
│  ├─ session.js               GoldenSession：项目会话读取/打开/重载/默认初始化/保存/导出
│  └─ app.js                   组装根：创建 app 上下文、视图切换、动作状态、生成/导出、事件绑定、init
└─ tests/
   ├─ core-probes.js           纯 Node 探针（core 三模块 + 样例生成物比对）
   └─ ui-smoke.js              jsdom 冒烟（需 jsdom；关键交互闭环）
```

可独立测试性：

| 层 | 文件 | 可测试方式 |
| --- | --- | --- |
| L0 纯逻辑 | `core/*.js` | Node 直接 `require`；`tests/core-probes.js` |
| L1 无 DOM 工具 | `app/util.js`、`app/config-model.js`、`app/asset-model.js` | 仅依赖 core / util，可 Node 加载（加载时需 core 全局） |
| L1 DOM/浏览器 | 其余 `app/*.js` | jsdom 或真实浏览器；`tests/ui-smoke.js` |

## 2. 加载顺序与依赖边界

`index.html` 末尾的脚本顺序是硬约束（经典脚本无模块解析）：

```text
core/config-generator.js → core/asset-generator.js → core/project-document.js → core/atlas-parser.js
→ app/util.js → app/dom.js → app/fs.js
→ app/config-model.js → app/asset-model.js
→ app/preview.js → app/config-render.js → app/asset-render.js → app/asset-preview.js
→ app/config-controller.js → app/asset-controller.js
→ app/shell.js → app/session.js → app/app.js
```

依赖方向（上层可调用下层，下层不反向要求上层）：

```text
core/*（纯生成 / 文档协议）
  ▲
util / dom / fs（通用工具与浏览器原语）
  ▲
config-model / asset-model（数据模型，不碰 DOM / 文件）
  ▲
preview / config-render / asset-render / asset-preview（视图渲染）
  ▲
config-controller / asset-controller（视图交互与校验刷新）
  ▲
shell / session（外壳状态、项目会话与持久化）
  ▲
app.js（唯一组装根；唯一允许同时认识所有模块的地方）
```

跨模块调用约定：

- `core/*` 与 `util/model` 层不接收 `app`；函数一律显式传参（`state` / `assetState` / 具体值）。
- 视图/外壳/会话模块用 `create(app)`（Controller 为 `create(app, render, ...)`）接收同一个 `app` 上下文；
  通过 `app` 读写共享状态并调用编排方法。`app.js` 是唯一给 `app` 挂方法的地方。
- 禁止把 `localStorage` / `sessionStorage` / IndexedDB 引入任何模块。

## 3. 状态归属（谁拥有什么）

| 状态 | 归属 | 说明 |
| --- | --- | --- |
| `refs` | `app`（`GoldenDom.getRefs(document)`） | 页面固定元素引用集中表；改 HTML id 只改 `dom.js` |
| `state` | `app`（由 `ConfigModel` 构造） | InkingConfig 编辑期 UI 状态，临时 id 仅用于 DOM，不写 JSON |
| `assetState` | `app`（由 `AssetModel` 构造） | 资源库 UI 状态：`{ assets: [{ key, assetId, name, remarks, atlasAssetId, atlasX, atlasY, atlasW, atlasH }] }`（独立资源图集五字段为 0） |
| `project` | `app`（由 `Session.createProjectSession` 构造） | 会话：目录句柄、三份文件位置、三份 `$comment`、分文件脏标记、输出目录句柄、错误 |
| `viewMode` | `app` | `'config'` 编辑 `InkingConfig.json`；`'asset'` 编辑 `AssetLibrary.json` |
| `draftErrors` | `app` | 草稿输入错误 `Map<domPath, message>`，跨视图共享、切换视图时清空 |
| `lastValidCode` / `currentErrors` / `hasBlockingErrors` | `app` | 最近一次该校验通过的生成物 / 当前错误 / 是否有阻塞错误 |
| `toast` | `app`（`GoldenDom.createToast`） | 全局提示（2.2s 自动消失） |
| `assetPreview` / object URL / token | `AssetPreview` 闭包 | 查看资源的面板状态（子图存图集页引用 + 矩形）；过期请求用 token 丢弃 |
| `pendingAssetImport` | `AssetView` 闭包 | 「导入资源」选择文件前的子文件夹 + 备注参数 |
| `atlasImport` / object URL / busy | `AssetView` 闭包 | 图集导入面板状态：JSON 文本与解析结果、图片 File 与预览 URL、每帧名称/勾选、子文件夹/备注；`projectRef` 变化时自动丢弃 |
| `saveTimer` | `Session` 闭包 | 500ms 防抖自动保存 |
| 临时 id 计数器 `nextId` | `util.js` 闭包 | `ConfigModel.buildStateFromView` 打开项目时 `resetIds()` 归零，资源库键接着递增 |

`project` 结构：

```js
{
  kind: 'fs' | 'fallback',
  handle, configDirHandle, configFileName, configName,       // config.json 位置
  targetDirHandle, targetFileName, targetName,               // InkingConfig.json 位置
  assetDirHandle, assetFileName, assetName,                  // AssetLibrary.json 位置
  configComment, targetComment, assetComment,                // 三份 $comment
  writable, components: [{ name, fileCount }],
  outputHandle, assetOutputHandle,                           // 两个输出目录句柄（会话级）
  dirty, configDirty, targetDirty, assetsDirty,              // 脏标记按文件分开
  saving, savePromise, lastError,
  error, errorFile                                           // 配置错误列表与出错文件
}
```

`state` 结构（供表单与 `ConfigModel.toSpec` 使用）：

```js
{
  generateDirectory: "../include",            // 源自 config.json generate.directory
  generateSourceDirectory: "../src/asset",    // 源自 config.json generate.sourceDirectory
  colorKeys: [{ id, name }],                  // 中间颜色键，不含 Background/Count
  tags: [{ id, name }],                       // 追加 Tag（原生五项由 generator 固定生成，不进 state）
  zoomLevels: [{ id, value }],                // 自定义缩放档位（0.25–4.0；顺序任意、允许重复）
  projectAssetPath, assetPath, assetEncryption,
  themes: [{ id, name, colors: { keyId: "AARRGGBB" } }], // 含 __background
  activeThemeId, initialThemeId,              // 颜色面板正在编辑 / _currentTheme 初值对应的主题
  options: {
    borderless, transparent, roundedCorners, backdrop, isFullScreen, alwaysOnTop,
    designWidth, designHeight
  }
}
```

临时 `id`（`ck_*` / `th_*` / `tg_*` / `zl_*` / `as_*`）只用于 DOM 路径和编辑期映射，不写进 JSON；写回时按名称与顺序序列化。
Tag 的 DOM 路径为 `tag:<id>`，错误路径 `tags[i]` 在 `ConfigModel.mapErrorPath` 映射回 `tag:<id>`；缩放档位同理
（DOM 路径 `zoomLevel:<id>`，错误路径 `zoomLevels[i]`）。`projectAssetPath` / `assetPath` / `assetEncryption`
的 DOM 路径与字段名相同，错误路径原样映射。资源库条目错误路径 `assets[i].*` 在 `AssetModel.mapAssetErrorPath`
映射回 `asset:<key>`；源文件输出目录错误路径为 `generate.sourceDirectory`。

## 4. 模块边界

### 4.1 `core/config-generator.js` — 只认 InkingConfig spec

导出：

| API | 作用 |
| --- | --- |
| `DEFAULT_SPEC` / `createDefaultSpec()` | 默认 spec 与深拷贝 |
| `NATIVE_TAGS` | 原生 Tag 固定五项：`Window` / `Scene` / `Component` / `Field` / `Void` |
| `ENCRYPTION_METHODS` | 资源加密枚举选项（当前仅 `none`） |
| `normalizeColor(value)` | 色值规范化为 8 位大写十六进制；接受 `#` / `0x` / 末尾 `u` / 6 位 RGB |
| `normalizeZoomLevels(levels)` | 缩放档位去重升序（生成用） |
| `validateSpec(spec)` | 返回 `[{ path, message }]`；结构/语义全量校验 |
| `generateCode(spec)` | 生成完整 `InkingConfig.h` 文本（仅由 `build` 在校验通过后调用） |
| `build(spec)` | `{ ok, errors, code }` 统一出口 |

`spec` 是纯数据、无 id 的稳定结构：

```js
{
  colorKeys: ["SurfaceWhite", ...],        // 中间颜色键，不含 Background / Count
  tags: ["CustomWidget", ...],             // 只列原生 Tag 之后的追加项
  themes: [{ name, colors: ["FFFCFAF8", ...] }], // colors 含 Background + 中间键，按序
  currentThemeIndex: 0,
  borderless: false, transparent: false, roundedCorners: false,
  backdrop: "FF000000", isFullScreen: false, alwaysOnTop: false,
  designWidth: 1080, designHeight: 720,
  zoomLevels: [0.25, 1.0, 4.0],
  projectAssetPath: "Asset",
  assetPath: "Asset",
  assetEncryption: "none"
}
```

边界要求：不读 DOM、不读文件、不用浏览器存储；输出骨架/API 改动只在这个文件里做，契约见 `InkingConfig生成契约.md`。

### 4.2 `core/asset-generator.js` — 只认资源库 spec

导出：

| API | 作用 |
| --- | --- |
| `DEFAULT_SPEC` / `createDefaultSpec()` | 默认 spec：含两个默认资源与深拷贝 |
| `MAX_ASSET_ID` | 4294967295（编号上限；0 保留为无效） |
| `DEFAULT_ASSETS` | 两个 Golden 默认资源常量（编号 1 图标 / 编号 2 字体），锁定不可改动/移除 |
| `normalizeAssetName(value)` / `assetPathError(value)` | 相对资源根（`Asset/`）路径的归一化与校验 |
| `escapeCppString(value)` | C++ 普通字符串字面量转义 |
| `validateSpec(spec)` | 编号/重复/路径/备注/默认资源锁定全量校验 |
| `generateCode(spec)` | 生成完整 `InkingAssetLibrary.cpp` 文本 |
| `build(spec)` | `{ ok, errors, code }` 统一出口 |

`spec` 为 `{ assets: [{ assetId, name, remarks }] }`，顺序即生成顺序。边界同 `config-generator.js`。

### 4.3 `core/project-document.js` — 只认 CXXCSS JSON 文档

负责三套独立 schema（详见 `CXXCSS配置格式.md`）：

- `PROJECT_FILE_NAME = "config.json"`，schema `cxxcss-project`；
- `INKING_CONFIG_FILE_NAME = "InkingConfig.json"`，schema `cxxcss-inking-config`；
- `ASSET_LIBRARY_FILE_NAME = "AssetLibrary.json"`，schema `cxxcss-asset-library`。

每个文档都有成对 API：

| 项目配置 | InkingConfig 配置 | 资源库配置 | 说明 |
| --- | --- | --- | --- |
| `parseProjectDocument(text)` | `parseInkingConfigDocument(text)` | `parseAssetLibraryDocument(text)` | 解析 + 校验；失败返回 `errors` |
| `projectDocumentToView(doc)` | `inkingDocumentToView(doc)` | `assetLibraryDocumentToView(doc)` | 文档 → 纯视图对象（不产生 id） |
| `projectViewToDocument(view, comment)` | `inkingViewToDocument(view, comment)` | `assetLibraryViewToDocument(view, comment)` | 视图 → 文档（保留/写入 `schema`、`version`） |
| `createDefaultProjectDocument()` | `createDefaultInkingConfigDocument(genSpec)` | `createDefaultAssetLibraryDocument()` | 初始化/覆盖默认用 |
| `validateProjectDocument(doc)` | `validateInkingConfigDocument(doc)` | `validateAssetLibraryDocument(doc)` | 单独校验（资源库含默认资源锁定校验） |
| 共用：`stringifyDocument(doc)`、`normalizeHex(value)`、`normalizeAssetName(value)`、`assetPathError(value)` |  |  |  |
| 默认资源：`DEFAULT_ASSETS`、`DEFAULT_ICON_*`、`DEFAULT_FONT_*`、`createDefaultAssets()`、`isDefaultAssetEntry(entry)` |  |  | 锁定常量与判断，UI 与校验层共用 |

边界：不碰文件系统/DOM；三套 schema 字段互不重叠（`config.json` 不认 InkingConfig 字段并给迁移提示，
`InkingConfig.json` / `AssetLibrary.json` 不认 `generate`）；不放 UI 临时状态；`$comment` 只在顶层进出。

### 4.4 `core/atlas-parser.js` — TexturePacker 图集 JSON 解析

导出：

| API | 作用 |
| --- | --- |
| `parseTexturePacker(source, options?)` | 解析 TexturePacker JSON Hash（`frames` 为对象）或 JSON Array（`frames` 为数组）；返回 `{ ok, errors, atlas }`，`atlas = { imageName, width, height, frames: [{ name, x, y, w, h }] }` |
| `probeImageSize(bytes)` | 从文件头读取图片像素尺寸（PNG / GIF），其它格式返回 `null` |
| `isFlagOn(value)` | 判定 TexturePacker 开关字段（`true` / `"true"` / `1` / `"1"` 均视为开启） |

校验规则（错误带 `code` 便于测试/UI 识别）：

- 帧带 `rotated` 或 `trimmed` 开关 → 分别报 `code: 'rotated'` / `'trimmed'` 并拒整份导入，文案点名帧并要求在
  TexturePacker 导出设置里关闭 Rotate（旋转）/ Trim（裁剪透明边）；
- `frame` 必须是 `{x, y, w, h}` 整数：`x/y ≥ 0`、`w/h > 0`；数组格式 `filename` 不能空/重复；
- 若给出 `meta.size` 或 `options.imageWidth/Height`，校验矩形不越界；两者都给出且不一致时报 `size-mismatch`；
  未给出尺寸时用帧的最大 `x+w` / `y+h` 作为展示尺寸。

边界：纯数据函数，不读文件、不碰 DOM。`app/asset-controller.js` 用 `<input type=file>` 读文本/PNG 头后调用。

### 4.5 `app/` 各模块

| 模块 | 职责 | 不负责 |
| --- | --- | --- |
| `util.js` | `esc`、`uid/resetIds`、`uniqueName`、`folderNameOfDirectory`、`formatAssetSize`、`isImageAssetName` | 不读业务状态 |
| `dom.js` | `getRefs(document)` 固定元素表（含 `atlasJsonInput` / `atlasImageInput`）、`createToast`、`triggerDownload`、`fallbackCopyToClipboard` | 不持有业务状态 |
| `fs.js` | `hasDirectoryPicker`、`readTextFromHandle`、`writeTextToHandle`、`ensureDirectoryPath`、`writeFileToHandle`、`sortComponents(folders, order)`、`listComponentFolders(dir, order)`、`resolveExistingFile`、`prefixErrors` | 不认 CXXCSS schema（解析在 `project-document.js` / `session.js`） |
| `config-model.js` | `BACKGROUND_KEY`、`parseDesignSize/parseZoomLevel/formatZoomInput`、`cssRgba`、`makeDefaultState`、`buildStateFromView`、`buildProjectConfigView`、`buildProjectView`、`serializeProjectConfigDocument`、`serializeInkingConfigDocument`、`toSpec`、按 id 查询（颜色键/主题/Tag/缩放）、`getActiveTheme`、`getColorByPath/setColorByPath`、`mapErrorPath`、`describeDomPath`、`generateDirectoryError`、`generateSourceDirectoryError` | 不碰 DOM/文件/全局 state |
| `config-render.js` | `renderColorPanel`、`renderColorKeysCard`、`renderTagsCard`、`renderThemesCard`、`renderOutputCard`、`renderSizeCard`、`renderZoomCard`、`renderOptionsCard`、`renderAssetCard`、`renderConfigEditor`（返回 HTML 字符串） | 不绑事件、不改状态（仅 `renderThemesCard` 回填失效的 `initialThemeId`） |
| `config-controller.js` | `renderEditor`（挂载 + 触发刷新）、`refresh`（`Gen.build(toSpec)` → 错误/预览/动作状态）、`selectTheme`、局部 DOM 同步、结构操作 `handleAction`、字段处理 `handleInput/handleChange/handleFocusOut/handleFocusIn`、生成目录字段更新 | 不写文件、不处理资源库/全局动作 |
| `asset-model.js` | `makeDefaultAssetView/makeDefaultAssetState`、`buildAssetStateFromView`、`buildAssetView`、`serializeAssetLibraryDocument`、`mapAssetErrorPath`、`getAssetEntryByKey/ById`、`getAtlasChildren`（负责透传 atlas 五字段） | 不碰 DOM/文件/全局 assetState |
| `asset-render.js` | `renderAtlasImportSection`（文件状态/解析错误/预览叠框/帧列表/导入按钮）、`renderAssetLibraryCard`（普通/图集页/子图行、级联移除提示）、`renderAssetOutputCard`、`renderAssetEditor` | 不绑事件 |
| `asset-preview.js` | `reset/current/syncPanel/close/viewEntry`；读 `Asset/<name>`（子图读所属图集页）→ 对象 URL；子图显示裁剪缩略图与矩形/图集信息、普通资源按图片/非图片显示；token 防过期 | 不改资源库条目；只读 `app.project/assetState` |
| `asset-controller.js` | `renderEditor`、`refresh`（`AssetGen.build` → 错误/预览/动作状态）、`handleInput/handleChange`（备注、图集子图名/子文件夹/勾选）、`handleAction`（导入/移除/查看/关闭预览 + 图集选择文件/切换帧/全选/取消/确认导入）、`handleAssetImportFiles`（普通导入）、`handleAtlasJsonFile/handleAtlasImageFile`（解析并刷新面板）、`resetAtlasImport`（切项目/离开时回收图片 URL 与状态） | 不写 JSON（经 `markDirty('assets')`）、不处理 InkingConfig 表单 |
| `preview.js` | `create(app)` → `applyFieldErrors`、`renderErrorBanner`（用 `ConfigModel.describeDomPath`）、`renderPreview`；另导出 `highlightCpp/highlightLine` | 不判断校验规则、不改业务状态 |
| `shell.js` | `renderProjectTree`、`syncProjectChrome`、`updateProjectStatus`、`syncOutputPathDisplays`、`syncOutputBindingUI`、输出路径/绑定状态计算、`clearOutputBindingIfMismatch`/`clearAssetOutputBindingIfMismatch`、`renderWelcomeView`、`renderProjectErrorView` | 不读写文件、不执行保存/生成 |
| `session.js` | `readProjectDirectory`、`createProjectSession`、`finishOpenProject`、`openProjectFromHandle/WithPicker/FromFallbackFiles`、`reloadProjectFromDisk`、`overwriteConfigWithDefault`、`resetDefaultConfig`、`scheduleAutoSave`、`saveConfigNow`、`handleSaveClick`、`downloadConfigJson` | 不渲染表单、不更新预览/按钮（经 `app.syncActionState` / `app.renderEditor`） |
| `app.js` | 创建 `app` 上下文与各模块；`TARGETS`/`getActiveTarget`；`markDirty/saveState`；`renderEditor`/`refreshDerived`/`otherViewBlockingError` 分派；`syncActionState`；`setViewMode`；`bindOutputDirectory/generateOutput`；`copyCode/downloadCode`；编辑器与全局事件委托；`bindEvents/init` | 不塞入任何卡片渲染/文件句柄细节/高亮实现 |

## 5. 关键流程

### 5.1 打开项目

- `app/session.js: openProjectWithPicker()` → `showDirectoryPicker({ id: 'cxxcss-project', mode: 'readwrite' })`。
- `openProjectFromFallbackFiles(files)` → 从 `webkitRelativePath` 解析根目录、三份 JSON 与组件目录，会话标记为只读。
- `readProjectDirectory(dirHandle, writable)`：
  1. `GoldenFS.listComponentFolders` 扫描一级子目录，统计文件数（忽略 `.gitkeep`），按 `DEFAULT_COMPONENT_FOLDERS` 顺序排序后补名字典序；
  2. 读 `config.json`（回退 `Config/config.json`）；
  3. 读 `InkingConfig.json`（回退 `Config/InkingConfig.json`）；
  4. 读 `AssetLibrary.json`（回退 `Config/AssetLibrary.json`）；**缺失不算错误**，按默认资源库（含编号 1、2）打开，首次保存/导入时创建；
  5. 校验三份文档，错误带文件名前缀返回（任一文件解析失败整体进入错误页）；`AssetLibrary.json` 存在但缺/改默认资源同样进入错误页。
- `finishOpenProject()`：成功时 `ConfigModel.buildStateFromView` 构造 `app.state`、`AssetModel.buildAssetStateFromView` 构造
  `app.assetState`，记录三份注释，重置 `viewMode = 'config'`、清空草稿/预览缓存/错误，再调用 `app.renderEditor()`；失败时进入只读错误页（不写回）。
- 缺文件处理在 `openProjectFromHandle()`：
  - 缺 `config.json`：确认后写三份默认 JSON（资源库含两个默认资源）+ 创建 `Asset/` 与默认空组件目录；
  - 缺 `InkingConfig.json`：确认后只写默认 `InkingConfig.json`；取消则放弃打开；
  - 缺 `AssetLibrary.json` 不提示，按默认资源库处理。

### 5.2 编辑、校验与保存

- 配置表单修改最终调用 `app.saveState()`（= `app.markDirty('target')`）；输出目录字段调用 `app.markDirty('config')`；
  资源库修改调用 `app.markDirty('assets')`；恢复默认内容调用 `app.markDirty('both')`。
- `markDirty` 只打对应文件的脏标记、重排 500ms 防抖自动保存并刷新侧栏状态；真正写文件在 `Session.saveConfigNow()`：
  - 只有 `configDirty` / `targetDirty` / `assetsDirty` 为真的文件才会被写；
  - 自动保存仅在 `hasBlockingErrors === false` 时进行；
  - 保存前检查 `app.otherViewBlockingError()`：另一视图有错时拒绝保存，避免写出有错误的文件；
  - 写失败的文件保留对应脏标记并写入 `project.lastError`；
  - 写入进行中产生的新修改会保留脏标记，写完后继续调度保存。
- 三个快照：`ConfigModel.serializeProjectConfigDocument`、`ConfigModel.serializeInkingConfigDocument`、
  `AssetModel.serializeAssetLibraryDocument`（各自保留注释）。
- 校验刷新入口 `app.refreshDerived()` 按 `viewMode` 分派：配置视图走 `config-controller.refresh()`（`Gen.build(ConfigModel.toSpec(state))`
  + 输出目录校验 + 草稿错误）；资源库视图走 `asset-controller.refresh()`（`AssetGen.build(AssetModel.buildAssetView(assetState))`
  + `generate.sourceDirectory` 校验 + 草稿错误）。两者都把结果写入 `app.lastValidCode/currentErrors/hasBlockingErrors`，
  再交给 `preview` 渲染、`app.syncActionState` 更新按钮与状态。

### 5.3 输出目录绑定与生成

- 浏览器从 `CXXCSS/` 句柄不能向上访问 `../include` 或 `../src/asset`，两个输出目录分别授权：
  `app.js: bindOutputDirectory()` 按当前视图把目录句柄存到 `project.outputHandle` 或 `project.assetOutputHandle`（会话级，不落盘）。
- 选择目录名与当前视图输出目录配置的末级目录名不同会二次确认；取消不绑定。
- 修改配置使末级目录名变化时，`shell.clearOutputBindingIfMismatch()` / `clearAssetOutputBindingIfMismatch()` 自动解绑。
- `app.js: generateOutput()`：
  1. 校验项目有效且无阻塞错误（含另一视图）；
  2. 只读模式 / 无目录写入能力 → `downloadCode()` 直接下载当前目标文件；
  3. 未绑定对应输出目录 → `await bindOutputDirectory()`（必须在用户手势同步链里调用 `showDirectoryPicker`）；
  4. 有脏文件 → `await session.saveConfigNow(false)`；
  5. 把 `app.lastValidCode` 写入对应输出句柄下的当前目标文件；失败按错误类型清除失效句柄并提示。

### 5.4 只读兼容模式

- 用 `<input type="file" webkitdirectory>` 读取三份 JSON 与有文件的一级子目录名；空目录（无 `.gitkeep`）不可见。
- 所有修改只在内存，侧栏显示「只读模式」；禁止绑定输出目录与导入资源。
- 「导出配置」下载 `config.json` + `InkingConfig.json` + `AssetLibrary.json`；「生成」按当前视图下载目标文件。
- `fallbackAssetFiles` 保存 `Asset/` 下的文件对象，供资源「查看」在只读模式使用。

### 5.5 资源库视图

- 侧栏 `InkingConfig.json` / `AssetLibrary.json` / `Asset/` 可点击（`data-tree-view="config" | "asset"`）；
  `app.setViewMode()` 切换视图、重置预览、清空草稿/错误缓存并重绘。
- 资产视图 = `asset-render` 的列表卡 + 输出卡；`asset-preview` 管理「查看」面板；`asset-controller` 负责导入/备注/移除。
- 导入资源（`asset-controller.startAssetImport` → `handleAssetImportFiles`）：
  1. 读取界面「子文件夹」「备注」，校验子文件夹（`Project.assetPathError`）与备注控制字符；
  2. 通过隐藏 `<input type="file" multiple>`（`assetImportInput`）选文件；
  3. 逐个文件计算 `name = 子文件夹/文件名`；同名已登记跳过；`assetId = 当前最大 + 1`；
     把文件内容写入 `Asset/<子文件夹>/...`；追加条目；
  4. `markDirty('assets')` 后防抖写回 `AssetLibrary.json`。
- 备注输入（`data-role="asset-remarks"`）由 `asset-controller.handleInput` 处理；默认资源
  （`Project.isDefaultAssetEntry`）行带「默认」标识、备注只读、移除禁用；`updateAssetRemarks` 与 `removeAssetEntry` 双保险拦截。
- 普通条目「移除」只删 `assets` 数组登记（确认），不删除 `Asset/` 文件；正在预览被移除的条目时 `AssetPreview.reset()`。
  图集页条目「移除」会同时移除其下所有子图登记（确认提示里写明数量）。
- 查看资源（`asset-preview.viewEntry`）：可写模式经目录句柄读 `Asset/<name>`，只读模式查 `fallbackAssetFiles`；
  图片生成 object URL 缩略图，非图片给大小/类型/下载链接；请求带 token，过期结果丢弃；关闭/切换视图/移除条目时回收 URL。
  图集子图条目按 `atlasAssetId` 找图集页读取 `Asset/<图集页 name>`，面板显示裁剪缩略图（`asset-sprite-crop` + 源图偏移/缩放）与矩形、所属图集信息。

### 5.6 图集导入（TexturePacker → 图集页 + 子图）

- 入口在资源库卡片的「导入图集」面板：`选择图集 JSON` / `选择图集图片` 两个隐藏 input（`atlasJsonInput` / `atlasImageInput`）。
- `handleAtlasJsonFile(file)` 读文本 → `Atlas.parseTexturePacker(text, options)`；`handleAtlasImageFile(file)` 生成预览 URL 并用
  `Atlas.probeImageSize` 从 PNG/GIF 头取尺寸；两者都会重新解析并 `app.renderEditor()` 重绘面板。
- 解析失败（含 Rotate / Trim / 越界 / `meta.size` 与实际图片不一致）时只显示错误列表并禁用导入；解析成功后
  `entries = [{ frameName, name, selected, x, y, w, h }]`，默认名称取帧名，与已有资源重名时自动加 `_2`、`_3` 后缀。
- 面板 DOM 状态：预览图 + 绝对定位的 `.atlas-frame-box`（按 `x/width` 等百分比摆放，点击触发 `toggle-atlas-frame`），
  右侧帧列表（复选框 / 子图名输入 / 矩形）与底部汇总、确认按钮。编辑名称/勾选/子文件夹/备注只走 `syncAtlasImportUI()`
  局部同步（不整块重绘，避免输入框失焦），`refresh()` 末尾也会重新调用它把 `applyFieldErrors` 清掉的行内错误补回。
- `confirmAtlasImport()`：校验全部通过后写入大图 `Asset/<子文件夹>/<图片文件名>`，追加一条图集页条目
  （`atlasAssetId = 0`，`name = <子文件夹>/<图片文件名>`）与若干子图条目（新 `assetId`、`atlasAssetId` 指向图集页、
  `atlasX/Y/W/H` 取 frame），`markDirty('assets')` 后重绘；子图名称在提交时 trim 并再次校验唯一。

## 6. 新增同级生成项（当前状态与步骤）

`app.js` 顶部的 `TARGETS` 现有两项：

```js
var TARGETS = [
  { id: 'inking-config', fileName: 'InkingConfig.h', summary: '主题配色 · 窗口选项 · 设计尺寸' },
  { id: 'asset-library', fileName: 'InkingAssetLibrary.cpp', summary: '资源编号 · 资源名称 · 资源备注' }
];
```

当前两个生成项已各自拆成独立 target 模块（`config-model/render/controller` 与 `asset-model/render/controller`），
但**仍不是插件化框架**：`app.js` 的 `viewMode` 分支、`shell.js` 项目树、`session.js` 读写仍按两项直连。
新增第三个同级生成项（例如 `XxxConfig.h`）的清单：

1. **`core/project-document.js`**：加新配置文件名/schema 常量、`validateXxxDocument`、`parseXxxDocument`、
   `xxxDocumentToView`、`xxxViewToDocument`、`createDefaultXxxDocument`；保持未知字段报错与独立 `$comment`。
2. **新生成器**：在 `core/` 增独立纯函数模块（不要塞进 `config-generator.js` / `asset-generator.js`），
   并在 `index.html` 的 core 脚本区登记。
3. **新 target 模块**：在 `app/` 按同样骨架增 `xxx-model.js` / `xxx-render.js` / `xxx-controller.js`
   （如需要专属导入/预览再单独拆），在 `index.html` 按依赖顺序登记。
4. **`app/session.js`**：`readProjectDirectory` / `openProjectFromFallbackFiles` 读取并校验新文件；
   `createProjectSession` 增加目录/文件名/注释/`dirty` 标记；新增对应序列化调用；`saveConfigNow` 按脏标记写新文件并把错误归到对应文件。
5. **`app/shell.js` 与 `app.js`**：项目树增加入口；`TARGETS` 登记新目标；`viewMode` 路由（`renderEditor` / `refreshDerived` /
   `syncActionState` / `otherViewBlockingError` / 输出句柄选择）纳入新视图；编辑器点击分派接入新 target 动作。
6. **`app/config-model.js`**：如果新生成项与 InkingConfig 共享字段（颜色键、主题、设计尺寸等），明确由谁 owns 并复用；
   不要把同一字段复制成第二份编辑状态。
7. **`config.json`**：在 `generate` 里为新输出目录加键；同步 `docs/CXXCSS配置格式.md`、样例 `CXXCSS/`、测试与契约文档。

## 7. 维护约束

- 当前阶段不引入 `localStorage` / `sessionStorage` / IndexedDB 保存项目数据；项目唯一真相是 CXXCSS 文件夹里的 JSON。
  未来 Golden 帮助用户管理项目时，若需持久化也只能保存项目入口/路径等管理信息，配置数据仍以文件夹内 JSON 为准。
- `core/*` 保持纯函数、可在 Node 中直接 `require`；DOM 与文件句柄逻辑只留在 `app/` 的 `dom/fs/preview/render/controller/shell/session/app.js`。
- 页面必须能直接 `file://` 打开：不要引入 ES Module、打包器或外部 CDN；新脚本要按依赖顺序加入 `index.html`。
- 配置写回必须互不串文件：改哪个文件只写哪个文件；三份文件注释各自保留。
- 任何配置字段新增/改名：同时更新 `core/project-document.js` 校验与视图转换、`docs/CXXCSS配置格式.md`、`CXXCSS/` 样例 JSON、对应 target model/render/controller。
- 默认资源（编号 1 图标 / 编号 2 字体）常量在 `core/project-document.js` 与 `core/asset-generator.js` 各有一份，必须同步；
  改动默认资源需同时更新两处常量、`CXXCSS/AssetLibrary.json` 样例、`src/asset/InkingAssetLibrary.cpp`、相关文档与 `tests/core-probes.js`。
- 图集字段（`atlasAssetId` / `atlasX` / `atlasY` / `atlasW` / `atlasH`）的校验在 `core/project-document.js` 与
  `core/asset-generator.js` 各自独立实现一份（与默认资源锁定的做法一致），改规则两边必须同步；坐标上限 2147483647
  对齐 C++ `int`。图集子图生成八字段初始化，独立资源维持三字段初始化。
- 图集导入的 Rotate / Trim 拦截在 `core/atlas-parser.js`，只影响导入阶段，`AssetLibrary.json` 不保存这两个标记。
- 生成代码改动：保持 `InkingConfig生成契约.md` / `InkingAssetLibrary生成契约.md` 里的骨架与校验；用严格 g++ 探针验证。
- 输出目录绑定是会话级状态，不要写进项目 JSON（属于浏览器权限，不是项目配置）。
- DOM/HTML 改动注意 `styles/` 已按层拆分（`base → config → responsive → asset`），保持这个加载顺序；
  改元素 id 同时改 `app/dom.js` 的 `getRefs`。

## 8. 自测入口

```bash
cd Golden/ProtoWeb
for f in core/*.js app/*.js tests/*.js; do node --check "$f"; done
node tests/core-probes.js

# jsdom 冒烟（需要 jsdom；本机可借用 WorkBuddy node 工作区）
NODE_PATH=/home/shyi/.workbuddy/binaries/node/workspace/node_modules node tests/ui-smoke.js
```
