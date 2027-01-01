# ProtoWeb 架构与扩展指南

`Golden/ProtoWeb` 是纯静态网页：无构建、无依赖，直接用 Chrome / Edge 打开
`Golden/ProtoWeb/index.html` 即可。目录内只有 7 个文件：

| 文件 | 角色 | 可独立测试 |
| --- | --- | --- |
| `index.html` | 页面骨架、顶栏按钮、侧栏项目树、预览区、只读模式与导入文件 input | 否 |
| `style.css` | 全部样式（沿用 InkingConfig 的配色体系） | 否 |
| `generator.js` | InkingConfig 代码生成器（纯函数，无 DOM） | 是（Node `require`） |
| `asset-generator.js` | InkingAssetLibrary.cpp 生成器（纯函数，无 DOM） | 是（Node `require`） |
| `project.js` | CXXCSS 配置文档协议（纯函数，无 DOM）：校验、视图转换、默认文档 | 是（Node `require`） |
| `app.js` | 浏览器交互层：项目会话、文件读写、配置/资源库两套视图、预览、保存/生成 | 需 DOM / 假句柄 |

## 1. 数据流总览

```text
打开 CXXCSS 文件夹（File System Access）
  │  或只读兼容模式（webkitdirectory <input>）
  ▼
project.js 读取三份 JSON + 列出组件目录
  ├─ config.json        → project.js 校验 → projectView（含 generate.directory / sourceDirectory）
  ├─ InkingConfig.json  → project.js 校验 → targetView（颜色/追加 Tag/主题/设计/窗口）
  └─ AssetLibrary.json  → project.js 校验 → assetView（资源编号/名称/备注；缺失按空库）
  ▼
app.buildStateFromView() → 配置 UI state；buildAssetStateFromView() → 资源库 UI state（带临时 id）
  ▼
viewMode = 'config' | 'asset'（侧栏点击 InkingConfig.json / AssetLibrary.json / Asset/ 切换）
  ├─ config 视图：renderEditor() 生成配置卡片 + 输出卡片
  └─ asset  视图：renderAssetLibraryCard() + renderAssetOutputCard()
  ▼
refreshDerived()（按 viewMode 分派）
  ├─ toSpec() → generator.build(spec) → lastValidCode（InkingConfig.h 预览）
  ├─ buildAssetView() → asset-generator.build() → lastValidCode（InkingAssetLibrary.cpp 预览）
  ├─ 合并草稿错误 / 目录错误 → 行内报错 + 顶部错误条
  ├─ syncActionState() → 保存/生成/下载/复制按钮与状态
  └─ 若有效且脏 → scheduleAutoSave()（500ms 防抖）
  ▼
saveConfigNow() 只写有改动的那一份 JSON（config / InkingConfig / AssetLibrary）
generateOutput() 保存脏文件后把 lastValidCode 写到当前视图绑定的输出目录
  ├─ config 视图 → <outputHandle>/InkingConfig.h
  └─ asset  视图 → <assetOutputHandle>/InkingAssetLibrary.cpp
```

## 2. 三个模块的边界

### 2.1 `generator.js` — 只认 InkingConfig spec

导出：

| API | 作用 |
| --- | --- |
| `DEFAULT_SPEC` / `createDefaultSpec()` | 默认 spec 与深拷贝 |
| `NATIVE_TAGS` | 原生 Tag 固定五项：`Window` / `Scene` / `Component` / `Field` / `Void` |
| `normalizeColor(value)` | 色值规范化为 8 位大写十六进制；接受 `#` / `0x` / 末尾 `u` / 6 位 RGB |
| `validateSpec(spec)` | 返回 `[{ path, message }]`；结构/语义全量校验 |
| `generateCode(spec)` | 生成完整 `InkingConfig.h` 文本（仅由 `build` 在校验通过后调用） |
| `build(spec)` | `{ ok, errors, code }` 统一出口 |

`spec` 是纯数据、无 id 的稳定结构：

```js
{
  colorKeys: ["SurfaceWhite", ...],        // 中间颜色键，不含 Background / Count
  tags: ["CustomWidget", ...],             // 只列原生 Tag 之后的追加项（原生五项固定）
  themes: [{ name, colors: ["FFFCFAF8", ...] }], // colors 含 Background + 中间键，按序
  currentThemeIndex: 0,
  borderless: false, transparent: false, roundedCorners: false,
  backdrop: "FF000000", isFullScreen: false, alwaysOnTop: false,
  designWidth: 1080, designHeight: 720,
  zoomLevels: [0.25, 1.0, 4.0],           // 自定义缩放档位；生成时去重升序
  projectAssetPath: "Asset",              // 项目资源位置（默认 CXXCSS 下的 Asset 文件夹；仅 Golden 等工具使用）
  assetPath: "Asset",                     // 运行期资源目录（相对 exe）
  assetEncryption: "none"                 // 资源加密方式（固定枚举选项）
}
```

边界要求：

- 不读 DOM、不读文件、不用 `localStorage`；
- 任何输出注释、字段改名、API 调整都只在这个文件里做；
- 生成的 `InkingConfig.h` 契约见 `InkingConfig生成契约.md`。

### 2.1.1 `asset-generator.js` — 只认资源库 spec

导出：

| API | 作用 |
| --- | --- |
| `DEFAULT_SPEC` / `createDefaultSpec()` | 默认 spec：`{ assets: [] }` 与深拷贝 |
| `MAX_ASSET_ID` | 4294967295（编号上限；0 保留为无效） |
| `normalizeAssetName(value)` / `assetPathError(value)` | 相对资源根（`Asset/`）路径的归一化与校验（与 `project.js` 同规则） |
| `escapeCppString(value)` | C++ 普通字符串字面量转义（`\`、`"`、`\n`、`\r`、`\t`） |
| `validateSpec(spec)` | 返回 `[{ path, message }]`：编号/重复/路径/备注全量校验 |
| `generateCode(spec)` | 生成完整的 `InkingAssetLibrary.cpp` 文本 |
| `build(spec)` | `{ ok, errors, code }` 统一出口 |

`spec` 为 `{ assets: [{ assetId, name, remarks }] }`，`assets` 顺序即生成顺序。
生成物骨架与校验见 `InkingAssetLibrary生成契约.md`。边界要求与 `generator.js` 相同（纯函数、不读 DOM/文件）。

### 2.2 `project.js` — 只认 CXXCSS JSON 文档

负责三套独立的文档 schema（详见 `CXXCSS配置格式.md`）：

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
| `validateProjectDocument(doc)` | `validateInkingConfigDocument(doc)` | `validateAssetLibraryDocument(doc)` | 单独的校验函数 |
| 共用：`stringifyDocument(doc)`（2 空格缩进 + 末尾换行）、`normalizeHex(value)`、`normalizeAssetName(value)`、`assetPathError(value)` |  |  |  |

边界要求：

- 不碰文件系统、不碰 DOM；
- 三套 schema 的字段互不重叠：`config.json` 不认 InkingConfig 字段并给出迁移提示，`InkingConfig.json` / `AssetLibrary.json` 不认 `generate`；
- 不要把 UI 临时状态（如当前编辑主题、草稿输入）放进这里；
- 注释 `$comment` 只在顶层进出，不参与业务判断。

### 2.3 `app.js` — 会话、文件、视图与交互

核心顶层状态：

```js
state     // 当前项目的 InkingConfig UI 状态；无项目/配置错误时为 null
assetState // 资源库 UI 状态：{ assets: [{ key, assetId, name, remarks }] }
viewMode  // 'config'（编辑 InkingConfig.json）| 'asset'（资源库视图/编辑 AssetLibrary.json）
project   // 当前项目会话；无项目时为 null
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
    error, errorFile                                          // 配置错误列表与出错文件
  }
```

`state` 结构（供表单与 `toSpec()` 使用）：

```js
{
  generateDirectory: "../include",            // 源自 config.json generate.directory
  generateSourceDirectory: "../src/asset",    // 源自 config.json generate.sourceDirectory
  colorKeys: [{ id, name }],                  // 中间颜色键，不含 Background/Count
  tags: [{ id, name }],                       // 追加 Tag（原生五项由 generator 固定生成，不进 state）
  zoomLevels: [{ id, value }],                // 自定义缩放档位（0.25–4.0；顺序任意、允许重复）
  projectAssetPath, assetPath, assetEncryption, // 资源路径与加密方式（字符串）
  themes: [{ id, name, colors: { keyId: "AARRGGBB" } }], // 含 __background
  activeThemeId, initialThemeId,              // 颜色面板正在编辑 / _currentTheme 初值对应的主题
  options: {
    borderless, transparent, roundedCorners, backdrop, isFullScreen, alwaysOnTop,
    designWidth, designHeight
  }
}
```

临时 `id`（`ck_*` / `th_*` / `tg_*` / `zl_*` / `as_*`）只用于 DOM 路径和编辑期映射，不写进 JSON；写回时按名称与顺序序列化。
Tag 的 DOM 路径为 `tag:<id>`，错误路径 `tags[i]` 在 `mapErrorPath` 中映射回对应 `tag:<id>`。
缩放档位同理：DOM 路径 `zoomLevel:<id>`，错误路径 `zoomLevels[i]` 映射回对应 `zoomLevel:<id>`。
`projectAssetPath` / `assetPath` / `assetEncryption` 的 DOM 路径与字段名相同，错误路径原样映射。
资源库条目错误路径 `assets[i].*` 在 `mapAssetErrorPath` 中映射回 `asset:<key>`；源文件输出目录错误路径为 `generate.sourceDirectory`。

## 3. 关键流程

### 3.1 打开项目

- `openProjectWithPicker()` → `showDirectoryPicker({ id: 'cxxcss-project', mode: 'readwrite' })`。
- `openProjectFromFallbackFiles(files)` → 从 `webkitRelativePath` 解析根目录、三份 JSON 与组件目录，会话标记为只读。
- `readProjectDirectory(dirHandle)`：
  1. 读 `config.json`（回退 `Config/config.json`）；
  2. 读 `InkingConfig.json`（回退 `Config/InkingConfig.json`）；
  3. 读 `AssetLibrary.json`（回退 `Config/AssetLibrary.json`）；**缺失不算错误**，按空库打开（`assetView = null`），首次保存/导入时创建；
  4. `listComponentFolders()` 扫描一级子目录，统计文件数（忽略 `.gitkeep`），按内置组件名顺序排序后补名字典序；
  5. 校验三份文档，错误带文件名前缀返回（任一文件解析失败整体进入错误页）。
- `finishOpenProject()`：成功时构建 `state` 与 `assetState`、记录三份注释、重置 `viewMode = 'config'`、重绘项目树与编辑器；失败时进入只读错误页（不写回）。
- 缺文件处理在 `openProjectFromHandle()`：
  - 缺 `config.json`：确认后写默认 `config.json` + 默认 `InkingConfig.json` + 默认 `AssetLibrary.json` + `Asset/` 与默认空组件目录；
  - 缺 `InkingConfig.json`：确认后只写默认 `InkingConfig.json`；取消则直接放弃打开；
  - 缺 `AssetLibrary.json` 不提示，按空库处理。

### 3.2 编辑与保存

- 所有 InkingConfig 表单修改最终调用 `saveState()` → `markDirty('target')`。
- 资源库修改（导入、编辑备注、移除条目）调用 `markDirty('assets')`。
- `generate.directory` 与 `generate.sourceDirectory` 输入调用 `markDirty('config')`。
- 重置默认调用 `markDirty('both')`（只重置 InkingConfig 配置，不动资源库）。
- `markDirty` 只打标记、更新状态并安排 500ms 防抖自动保存；真正写文件在 `saveConfigNow()`：
  - 只有 `configDirty` / `targetDirty` / `assetsDirty` 为真的文件才会被写；
  - 自动保存仅在 `hasBlockingErrors === false` 时进行；
  - 保存前检查 `otherViewBlockingError()`：另一视图有错时同样拒绝保存，避免把有错误的文件写出；
  - 写失败的文件保留对应脏标记，并写入 `project.lastError`；
  - 写入进行中产生的新修改会保留脏标记，写完后继续调度保存。
- 三个快照：

```js
serializeProjectConfigDocument()  // config.json（generate.directory / sourceDirectory + 自己的 $comment）
serializeInkingConfigDocument()   // InkingConfig.json（颜色/主题/设计/窗口 + 自己的 $comment）
serializeAssetLibraryDocument()   // AssetLibrary.json（assets 列表 + 自己的 $comment）
```

### 3.3 输出目录绑定与生成

- 浏览器从 `CXXCSS/` 句柄不能向上访问 `../include` 或 `../src/asset`，因此两个输出目录需要分别授权：
  `bindOutputDirectory()` 打开目录选择器并按 `viewMode` 保存 `project.outputHandle` 或 `project.assetOutputHandle`（会话级，不落盘）。
- 若选择目录名与当前视图的输出目录配置（`generate.directory` / `generate.sourceDirectory`）最后一级不同，会弹确认；取消则不绑定。
- 修改目录配置导致末级目录名变化时 `clearOutputBindingIfMismatch()` / `clearAssetOutputBindingIfMismatch()` 自动解绑，避免写错目录。
- `generateOutput()`（按 `viewMode` 选择目标与句柄）：
  1. 校验当前项目有效且无阻塞错误（含另一视图）；
  2. 只读模式 / 无目录写入能力 → 直接下载当前目标文件（`InkingConfig.h` 或 `InkingAssetLibrary.cpp`）；
  3. 未绑定对应输出目录 → 先 `await bindOutputDirectory()`（必须在用户手势同步链里调用 `showDirectoryPicker`，不能先 await 文件写入）；
  4. 若有脏文件 → `await saveConfigNow(false)`；
  5. 把 `lastValidCode` 写入 `<对应 output handle>/<当前目标文件名>`，失败时提示并清除失效句柄。

### 3.4 只读兼容模式

不支持目录写入时使用 `<input type="file" webkitdirectory>`：

- 可读取三份 JSON 与有文件的一级子目录名；空目录（没有 `.gitkeep`）在 `webkitdirectory` 下不可见；
- 所有修改只在内存，状态显示「只读模式」；
- 「导出配置」下载 `config.json` + `InkingConfig.json` + `AssetLibrary.json`；
- 「生成」按当前视图下载 `InkingConfig.h` 或 `InkingAssetLibrary.cpp`；
- 资源库视图下「导入资源」按钮禁用（无法写入或复制到 `Asset/`）；
- 重新选择文件夹通过同一个隐藏 input 完成。

### 3.5 资产视图与导入资源

- 侧栏项目树中 `InkingConfig.json` / `AssetLibrary.json` / `Asset/` 可点击（`data-tree-view="config" | "asset"`）；
  `setViewMode()` 切换视图并重绘项目树与编辑器，配置与资源库各自保留独立状态（`state` / `assetState`）。
- 资产视图 = `renderAssetLibraryCard()` + `renderAssetOutputCard()`；预览区显示生成的 `InkingAssetLibrary.cpp`。
- 导入资源（`startAssetImport()` → `handleAssetImportFiles(files)`）：
  1. 读取界面上的可选「子文件夹」与「备注」，校验子文件夹（`Project.assetPathError`）；
  2. 通过隐藏 `<input type="file" multiple>`（`assetImportInput`）选文件；
  3. 逐个文件：计算 `name = 子文件夹/文件名`（无子文件夹则文件名），同名已登记则跳过；
     分配 `assetId = 当前最大编号 + 1`；把文件内容写入 `Asset/<子文件夹>/.../<文件名>`（逐级 `getDirectoryHandle({create:true})`）；
     追加条目；
  4. `markDirty('assets')` 后 500ms 防抖写回 `AssetLibrary.json`。
- 备注输入（`data-role="asset-remarks"`）实时改 `entry.remarks` 并 `markDirty('assets')`；
  「移除」只从 `assets` 数组删除条目（需确认），不删除 `Asset/` 里的文件。
- 校验与预览由 `refreshAssetView()` 完成：`asset-generator.build()` 的错误经 `mapAssetErrorPath()` 映射为行内 `asset:<key>` 错误，
  源文件输出目录错误映射为 `generate.sourceDirectory`。

## 4. 新增同级生成项（当前状态与步骤）

`app.js` 顶部的 `TARGETS` 现有两项：

```js
var TARGETS = [
  { id: 'inking-config', fileName: 'InkingConfig.h', summary: '主题配色 · 窗口选项 · 设计尺寸' },
  { id: 'asset-library', fileName: 'InkingAssetLibrary.cpp', summary: '资源编号 · 资源名称 · 资源备注' }
];
```

`getActiveTarget()` 按 `viewMode` 返回对应项；`project.js` 已实现三份文档；`app.js` 的 `readProjectDirectory` /
`finishOpenProject` / 保存/生成已覆盖两份生成物（`InkingConfig.h` 与 `InkingAssetLibrary.cpp`）。

注意：**目前仍不是插件化框架**。新增第三个同级生成项（例如 `XxxConfig.h`）仍需按下列清单改代码：

1. **`project.js`**：加新的配置文件名/schema 常量、`validateXxxDocument`、
   `parseXxxDocument`、`xxxDocumentToView`、`xxxViewToDocument`、`createDefaultXxxDocument`；
   保持未知字段报错与独立 `$comment`。
2. **`app.js` 项目会话与 I/O**：
   - `readProjectDirectory` / `openProjectFromFallbackFiles` 读取并校验新文件；
   - `createProjectSession` 增加对应目录/文件名/注释/`dirty` 标记/输出句柄；
   - 新增 `serializeXxxDocument`；
   - `saveConfigNow` 按脏标记写入新文件，失败时保留对应脏标记；`otherViewBlockingError` 纳入新视图的校验。
3. **代码生成器**：为新生成项增加独立的纯函数模块（不要塞进 `generator.js` 或 `asset-generator.js`）；
   在 `TARGETS` 登记 `fileName`，并在 `config.json` 的 `generate` 里为它的输出目录加一个键。
4. **界面**：新增视图渲染与事件处理；侧栏项目树同步增加入口；`viewMode` 增加对应分支。

在继续加生成项之前，值得先把 InkingConfig 的表单逻辑从 `app.js` 抽成独立模块，
并明确哪些字段是跨生成项共享的（颜色键、主题、设计尺寸极可能共享），避免每加一个文件复制一遍状态。

## 5. 维护约束

- 当前阶段不引入 `localStorage` / `sessionStorage` / IndexedDB 保存项目数据；项目唯一真相是 CXXCSS 文件夹里的 JSON。
  未来 Golden 会帮助用户管理项目，届时若需要持久化，也只能保存项目入口/路径等管理信息，配置数据仍以文件夹内 JSON 为准。
- `project.js`、`generator.js` 与 `asset-generator.js` 保持纯函数、可在 Node 中直接 `require` 测试；DOM 与文件句柄逻辑只留在 `app.js`。
- 配置写回必须互不串文件：改哪个文件只写哪个文件；三份文件的注释各自保留。
- 任何配置字段新增/改名：同时更新 `project.js` 校验与视图转换、`CXXCSS配置格式.md`、`CXXCSS/` 样例 JSON。
- 生成代码改动：保持 `InkingConfig生成契约.md` / `InkingAssetLibrary生成契约.md` 里的骨架与校验；用严格 g++ 探针验证。
- 输出目录绑定是会话级状态，不要写进项目 JSON（属于浏览器权限，不是项目配置）。
