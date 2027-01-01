# Golden

Golden 是 InkingFlatUp 的可视化配置 / 代码生成工具。当前只有 `ProtoWeb` 一个临时网页实现，
已接入两个生成项：

- `include/InkingConfig.h`（由 `CXXCSS/InkingConfig.json` 驱动）；
- `src/asset/InkingAssetLibrary.cpp`（由 `CXXCSS/AssetLibrary.json` 驱动，资源唯一真相源）。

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

样例项目 `CXXCSS/` 已包含：

```text
CXXCSS/
├─ config.json         Golden 项目配置（schema cxxcss-project）
├─ InkingConfig.json   InkingConfig 配置（schema cxxcss-inking-config）
├─ AssetLibrary.json   资源库配置（schema cxxcss-asset-library；资源唯一真相源）
├─ Asset/              ProjectAssetPath 默认指向的项目资源目录
│  └─ Icon/inking-logo.png   默认示例资源（编号 1）
├─ Button/ Panel/ Label/ Image/ Text/ Theme/ Atlas/   （目前为空，.gitkeep 占位）
```

## 目录

```text
Golden/
├─ README.md
├─ docs/
│  ├─ CXXCSS配置格式.md              目录约定 + 三份 JSON 的字段、校验、缺失处理、生成路径
│  ├─ ProtoWeb架构.md                模块边界、数据流、状态与保存语义、新增同级生成项清单
│  ├─ InkingConfig生成契约.md        生成头文件的骨架、公开 API、枚举联动、默认值、校验、严格编译验证
│  ├─ InkingAssetLibrary生成契约.md  资源库 JSON、生成 cpp 的骨架、导入规则、校验、验证方式
│  └─ 使用与验收.md                  操作流程、常见问题排查、逐项验收清单、已知边界
└─ ProtoWeb/
   ├─ index.html
   ├─ style.css
   ├─ generator.js            InkingConfig.h 纯生成器（Node 可直接 require）
   ├─ asset-generator.js      InkingAssetLibrary.cpp 纯生成器（Node 可直接 require）
   ├─ project.js              CXXCSS 三份 JSON 的纯文档协议（校验/视图转换/默认文档）
   └─ app.js                  浏览器交互、文件系统读写、配置/资源库视图与预览
```

## 当前实现状态（2026-12-31）

- 已实现：CXXCSS 文件夹即项目；`config.json` / `InkingConfig.json` / `AssetLibrary.json` 独立读写、
  各自保留 `$comment`；错放字段/未知字段报错；颜色键/主题/初始主题/设计尺寸/窗口选项联动编辑；
  Tag 枚举（原生 `Window`→`Void` 固定只读，仅允许在 `Void` 后追加，支持改名/排序/删除）；
  实时预览与字段级校验；有效改动 500ms 防抖自动保存（只写有改动的文件）；
  两个输出目录绑定（会话级）并分别写入 `InkingConfig.h` 与 `InkingAssetLibrary.cpp`；下载/复制兜底；
  资源库视图（点击 `Asset/` 进入）：导入资源（不重复编号、子文件夹、备注、复制到 `Asset/`）、
  逐条改备注、移除登记、查看资源（图片缩略预览/非图片信息与下载）；只读兼容模式（导出三份 JSON + 下载当前目标文件）；错误页可重新读取或覆盖默认；
  空文件夹初始化（三份配置 + `Asset/` + 空组件目录）。
- 未实现：通用 target 插件框架、跨设备/持久化输出目录授权、真实浏览器自动化测试；
  `app.js` 仍把两个视图写在一起（尚未抽成独立 target 模块）。
- 注意：写回目录需 Chrome/Edge 且直接打开页面；WorkBuddy 内嵌预览若拦截目录选择器，请直接打开
  `index.html` 或使用只读载入。

## 改动时先看哪里

| 要改什么 | 先读 / 改哪里 |
| --- | --- |
| 新增/修改 CXXCSS JSON 字段 | `docs/CXXCSS配置格式.md` → `ProtoWeb/project.js` → 同步 `CXXCSS/` 样例 |
| 改生成头文件骨架/API/默认值 | `docs/InkingConfig生成契约.md` → `ProtoWeb/generator.js` → 严格 g++ 验证 |
| 改资源库 JSON/生成 cpp/导入规则 | `docs/InkingAssetLibrary生成契约.md` → `ProtoWeb/asset-generator.js` / `project.js` → 严格 g++ 验证 |
| 改页面交互/保存/输出绑定 | `docs/ProtoWeb架构.md` → `ProtoWeb/app.js` → `docs/使用与验收.md` 清单 |
| 新增同级生成项 | `docs/ProtoWeb架构.md` 第 4 节（当前非插件化，需按清单改） |
| 改视觉样式 | `ProtoWeb/style.css`（配色变量在 `:root`，沿用 InkingConfig 调色板） |
