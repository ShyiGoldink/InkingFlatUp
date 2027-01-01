# Golden

Golden 是 InkingFlatUp 的可视化配置 / 代码生成工具。当前只有 `ProtoWeb` 一个临时网页实现，
已接入两个生成项：

- `include/InkingConfig.h`（由 `CXXCSS/InkingConfig.json` 驱动）；
- `src/asset/InkingAssetLibrary.cpp`（由 `CXXCSS/AssetLibrary.json` 驱动，资源唯一真相源）。

资源库还支持从 TexturePacker 导出的图集（JSON Hash / JSON Array + 大图）导入：大图登记为普通资源，
每个小图登记为子图条目（`atlasAssetId` + `atlasX/Y/W/H`）；导入时强制拒绝 `rotated` / `trimmed` 帧
并提示在导出设置里关闭 Rotate（旋转）与 Trim（裁剪透明边）。

核心原则：**当前阶段 Golden 不替用户做项目管理，但以后 Golden 会帮助用户管理项目。**
现阶段项目边界是用户自己的 `CXXCSS` 文件夹，配置数据只存在文件夹里的 JSON，
浏览器不维护项目列表、不用 `localStorage` 存项目；未来 Golden 将承担项目管理职责
（例如项目列表、新建/打开/切换项目等），项目配置的唯一真相仍是 `CXXCSS` 文件夹里的 JSON。

## 快速开始

1. 用 Chrome / Edge 打开 `Golden/ProtoWeb/index.html`。
2. 点击「打开 CXXCSS」选择仓库根目录的 `CXXCSS/`（或自己的 CXXCSS 文件夹）。
3. 修改主题/颜色/设计尺寸/窗口选项/Tag 追加项，或修改「项目输出」里的输出目录；有效改动会自动写回对应 JSON。
4. 首次生成时授权项目里的 `include/` 目录（因为它在 CXXCSS 文件夹之外），然后点击「生成 InkingConfig.h」。
5. 点击侧栏 `Asset/`（或 `AssetLibrary.json`）进入资源库：填可选子文件夹/备注后点「导入资源」，
   文件会被复制到 `Asset/<子文件夹>/` 并分配不重复编号；点击「生成 InkingAssetLibrary.cpp」时授权 `src/asset/` 目录。
6. 在资源库视图的「导入图集」面板分别选择 TexturePacker 导出的图集 JSON 与大图：预览叠框可点选/取消帧，
   子图名可逐个修改（要求全局唯一，撞名自动加 `_2` 后缀）；确认后大图写入 `Asset/Atlas/`（默认子文件夹），
   大图与每个选中子图各追加一条 `AssetLibrary.json` 条目。TexturePacker 导出必须关闭 Rotate（旋转）与
   Trim（裁剪透明边），否则整份导入会被拒绝并给出提示。

样例项目 `CXXCSS/` 已包含：

```text
CXXCSS/
├─ config.json         Golden 项目配置（schema cxxcss-project）
├─ InkingConfig.json   InkingConfig 配置（schema cxxcss-inking-config）
├─ AssetLibrary.json   资源库配置（schema cxxcss-asset-library；资源唯一真相源）
├─ Asset/              ProjectAssetPath 默认指向的项目资源目录
│  ├─ Icon/inking-logo.png                默认示例资源（编号 1，锁定不可改动/移除）
│  └─ Font/LXGWWenKaiLite-Regular.ttf     项目默认字体（编号 2，锁定不可改动/移除）
├─ Button/ Panel/ Label/ Image/ Text/ Theme/ Atlas/   （目前为空，.gitkeep 占位）
```

## 目录

```text
Golden/
├─ README.md
├─ docs/
│  ├─ CXXCSS配置格式.md              目录约定 + 三份 JSON 的字段、校验、缺失处理、生成路径
│  ├─ ProtoWeb架构.md                分层规划、模块边界、状态归属、数据流、新增同级生成项清单
│  ├─ InkingConfig生成契约.md        生成头文件的骨架、公开 API、枚举联动、默认值、校验、严格编译验证
│  ├─ InkingAssetLibrary生成契约.md  资源库 JSON、生成 cpp 的骨架、导入规则、校验、验证方式
│  └─ 使用与验收.md                  操作流程、常见问题排查、逐项验收清单、已知边界
└─ ProtoWeb/                         纯静态页面：无构建、无依赖，直接打开 index.html
   ├─ index.html                     页面骨架 + 样式/脚本按依赖顺序加载
   ├─ assets/
   │  ├─ logo.png                    Golden 品牌图标（顶栏与 favicon）
   │  └─ LXGWWenKaiLite-Regular.ttf  页面默认字体（与 CXXCSS/Asset/Font/ 下默认字体同文件）
   ├─ styles/                        样式（按 base → config → responsive → asset 顺序加载）
   │  ├─ base.css                    字体/设计令牌/顶栏/按钮/布局/侧栏/预览卡
   │  ├─ config.css                  配置视图卡片/枚举/主题/配色/尺寸/窗口/项目输出/欢迎与错误页
   │  ├─ responsive.css              外壳与配置视图响应式断点
   │  └─ asset.css                   资源库视图（资源行/导入区/预览面板/窄屏断点）
   ├─ core/                          L0 纯逻辑：无 DOM/文件系统，Node 可直接 require
│  ├─ config-generator.js         InkingConfig.h 生成器
│  ├─ asset-generator.js          InkingAssetLibrary.cpp 生成器
│  ├─ project-document.js         CXXCSS 三份 JSON 文档协议（校验/视图转换/默认文档）
│  └─ atlas-parser.js             TexturePacker 图集 JSON 解析（Hash/Array、Rotate/Trim 拦截、边界校验）
   ├─ app/                           L1 浏览器层：模型 / 渲染 / 控制 / 外壳 / 会话分离
   │  ├─ util.js / dom.js / fs.js    通用工具、DOM 引用与下载、文件系统封装
   │  ├─ config-model.js             配置视图状态模型（state ↔ 文档视图 / spec、错误路径映射）
   │  ├─ config-render.js            配置视图卡片 HTML
   │  ├─ config-controller.js        配置视图挂载、校验刷新、结构操作、字段事件
   │  ├─ asset-model.js              资源库状态模型（assetState ↔ 文档视图、错误路径映射）
   │  ├─ asset-render.js             资源库列表卡与输出卡 HTML
   │  ├─ asset-preview.js            查看资源预览（读文件、object URL、token 防过期）
   │  ├─ asset-controller.js         资源库挂载、校验刷新、导入/备注/移除/查看
   │  ├─ preview.js                  C++ 高亮、字段行内错误、顶部错误条、预览面板
   │  ├─ shell.js                    侧栏项目树、保存状态、输出路径/绑定状态、欢迎页/错误页
   │  ├─ session.js                  项目会话读取/打开/重载/默认初始化/保存/导出
   │  └─ app.js                      组装根：视图切换、动作状态、生成/导出、事件绑定与 init
   └─ tests/
      ├─ core-probes.js              纯 Node 探针（core 三模块 + 样例生成物比对）
      └─ ui-smoke.js                 jsdom 冒烟（需 jsdom；完整交互闭环）
```

更细的加载顺序、依赖方向、状态归属与扩展清单见 `docs/ProtoWeb架构.md`。

## 当前实现状态（2027-01-01）

- 已实现：CXXCSS 文件夹即项目；`config.json` / `InkingConfig.json` / `AssetLibrary.json` 独立读写、
  各自保留 `$comment`；错放字段/未知字段报错；颜色键/主题/初始主题/设计尺寸/窗口选项联动编辑；
  Tag 枚举（原生 `Window`→`Void` 固定只读，仅允许在 `Void` 后追加，支持改名/排序/删除）；
  实时预览与字段级校验；有效改动 500ms 防抖自动保存（只写有改动的文件）；
  两个输出目录绑定（会话级）并分别写入 `InkingConfig.h` 与 `InkingAssetLibrary.cpp`；下载/复制兜底；
  资源库视图（点击 `Asset/` 进入）：导入资源（不重复编号、子文件夹、备注、复制到 `Asset/`）、
  逐条改备注（默认资源只读）、移除登记（默认资源禁移除、普通条目只删登记不删文件）、
  查看资源（图片缩略预览/非图片信息与下载）；两个默认资源（编号 1 图标、编号 2 字体）锁定：
  校验层强制存在且 `assetId`/`name`/`remarks` 不可改动，默认文档/新建/覆盖默认都带上这两项，
  `AssetLibrary.json` 缺失时按默认资源库打开；只读兼容模式（导出三份 JSON + 下载当前目标文件）；
  图集导入（TexturePacker JSON Hash/Array + 大图）：预览叠框选帧、子图名编辑与唯一性校验、
  强制拒绝 Rotate/Trim 帧、生成图集页条目与子图条目（`atlasAssetId`/`atlasX/Y/W/H`）、
  子图裁剪预览、图集页移除级联子图、`atlasAssetId` 自指/嵌套/悬空校验；
  错误页可重新读取或覆盖默认；空文件夹初始化（三份配置 + `Asset/` + 空组件目录）。
- 结构：已按 `core/`（纯逻辑）、`app/`（模型/渲染/控制/外壳/会话分层）、`styles/`、`assets/`、`tests/` 拆分；
  配置视图与资源库视图各自独立为 `config-*` / `asset-*` 模块，`app.js` 只做组装与编排。
- 未实现：通用 target 插件框架（两个 target 已模块化，但 `app.js` 的视图路由与 `session.js` 的文件读写仍按两项直连）、
  跨设备/持久化输出目录授权、真实浏览器自动化测试（当前用 Node 探针 + jsdom 冒烟）。
- 注意：写回目录需 Chrome/Edge 且直接打开页面；WorkBuddy 内嵌预览若拦截目录选择器，请直接打开
  `index.html` 或使用只读载入。

## 改动时先看哪里

| 要改什么 | 先读 / 改哪里 |
| --- | --- |
| 新增/修改 CXXCSS JSON 字段 | `docs/CXXCSS配置格式.md` → `ProtoWeb/core/project-document.js` → `app/config-model.js` 或 `app/asset-model.js` → 同步 `CXXCSS/` 样例 |
| 改生成头文件骨架/API/默认值 | `docs/InkingConfig生成契约.md` → `ProtoWeb/core/config-generator.js` → `app/config-model.js` 视图转换 → 严格 g++ 验证 |
| 改资源库 JSON/生成 cpp/导入规则 | `docs/InkingAssetLibrary生成契约.md` → `ProtoWeb/core/asset-generator.js` / `core/project-document.js`（默认资源常量两处同步）→ 严格 g++ 验证 |
| 改图集解析/导图集切分 | `docs/CXXCSS配置格式.md` 第 4.2 节 → `ProtoWeb/core/atlas-parser.js` → `app/asset-controller.js`（`atlasImport` 状态/校验/导入）→ `app/asset-render.js`（面板）→ 同步 `tests/core-probes.js` / `tests/ui-smoke.js` |
| 改配置视图交互/校验刷新 | `docs/ProtoWeb架构.md` → `ProtoWeb/app/config-controller.js`（卡片改 `config-render.js`，状态转换改 `config-model.js`） |
| 改资源库视图/导入/预览 | `ProtoWeb/app/asset-controller.js` / `asset-render.js` / `asset-preview.js` / `asset-model.js` |
| 改项目会话/保存/输出绑定/生成 | `ProtoWeb/app/session.js` / `shell.js` / `app.js` |
| 新增同级生成项 | `docs/ProtoWeb架构.md` 第 6 节（当前仍非插件化，按清单接线） |
| 改视觉样式 | `ProtoWeb/styles/`（配色变量在 `base.css` 的 `:root`，沿用 InkingConfig 调色板；保持加载顺序 base → config → responsive → asset） |
| 改动后自测 | `docs/ProtoWeb架构.md` 第 8 节（`core-probes.js` + `ui-smoke.js`） |
