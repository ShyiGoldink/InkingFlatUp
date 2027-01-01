# CXXCSS 项目目录与配置格式

CXXCSS 文件夹就是 Golden 的项目边界。Golden 不维护项目列表，也不把项目状态存在浏览器里；
打开一个 CXXCSS 文件夹、读取其中配置，即视为打开一个项目。

## 1. 目录结构

```text
CXXCSS/
├─ config.json          Golden 项目配置（项目级，只管生成到哪里）
├─ InkingConfig.json    InkingConfig 配置（颜色键 / 追加 Tag / 主题 / 设计尺寸 / 窗口选项 / 缩放档位 / 资源与加密）
├─ AssetLibrary.json    资源库配置（资源编号 / 名称 / 备注，唯一真相源）
├─ Asset/               项目资源目录（ProjectAssetPath 默认指向这里；资源文件本体都在这里）
│  └─ Icon/             子文件夹示例（如 Icon/inking-logo.png）
├─ Button/              组件目录（目前为空，保留给后续组件生成）
├─ Panel/
├─ Label/
├─ Image/
├─ Text/
├─ Theme/
└─ Atlas/
```

约定：

- `config.json`、`InkingConfig.json` 与 `AssetLibrary.json` 职责分开，互不混放字段。
- 资源库 `AssetLibrary.json` 是项目资源的唯一真相源；资源文件本体位于 `Asset/<name>`。
- 组件文件夹只按实际目录名展示，不在配置里预先枚举；页面读取文件夹列表并显示其中文件数（忽略 `.gitkeep`，显示为「空」）。
- 仓库根目录自带一份样例 `CXXCSS/`，可直接用 Golden 打开。
- 读取时兼容旧式 `Config/` 位置：`Config/config.json`、`Config/InkingConfig.json`、`Config/AssetLibrary.json` 也能被识别；
  写回时会写回读到的位置。新建项目默认写在 `CXXCSS/` 根下。

## 2. `config.json`：Golden 项目配置

只描述项目本身，不包含 InkingConfig 的主题、颜色、设计尺寸、窗口设置。

```json
{
  "$comment": [
    "Golden 项目配置：只描述项目本身（生成到哪里），不包含 InkingConfig 的主题 / 颜色 / 设计 / 窗口。",
    "CXXCSS 文件夹即项目：config.json（本文件）+ InkingConfig.json（InkingConfig 配置）+ AssetLibrary.json（资源库）+ 若干组件文件夹。",
    "generate.directory：生成物输出目录，相对 CXXCSS 文件夹解释，默认 ../include。"
  ],
  "schema": "cxxcss-project",
  "version": 1,
  "generate": {
    "directory": "../include",
    "sourceDirectory": "../src/asset"
  }
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `$comment` | 否 | 字符串或字符串数组；项目文件自己的注释，写回时原样保留 |
| `schema` | 建议 | 写了必须是 `"cxxcss-project"` |
| `version` | 建议 | 写了必须是 `1` |
| `generate` | 否 | 缺省等价于 `directory = "../include"`、`sourceDirectory = "../src/asset"`；写回时会补全 |
| `generate.directory` | 否 | 头文件输出目录（`InkingConfig.h`）；非空字符串，不能含控制字符/换行 |
| `generate.sourceDirectory` | 否 | C++ 源文件输出目录（`InkingAssetLibrary.cpp`）；非空字符串，不能含控制字符/换行；相对 CXXCSS 解释，默认 `../src/asset` |

校验规则：

- 未知顶层字段报错。
- 如果误把 `colorKeys` / `tags` / `themes` / `currentTheme` / `design` / `window` / `zoomLevels` /
  `projectAssetPath` / `assetPath` / `assetEncryption` 写进 `config.json`，
  报错会明确提示「InkingConfig 的数据不放在 config.json；请放到 InkingConfig.json」。
- `generate` 里只认 `directory` 与 `sourceDirectory`，其他键报错。

## 3. `InkingConfig.json`：InkingConfig 配置

只保存生成 `InkingConfig.h` 所需的数据。

```json
{
  "$comment": [
    "InkingConfig 配置：由 Golden 读取后生成同级的 InkingConfig.h。",
    "与 Golden 项目配置 config.json 分离：这里只管颜色键、主题、初始主题、设计尺寸、窗口选项。",
    "颜色值为 8 位十六进制 AARRGGBB；colorKeys 按 ColorKey 枚举顺序列出，Background 固定第一位，Count 哨兵不写。",
    "tags 只列追加在原生 Tag（Window / Scene / Component / Field / Void）之后的项；原生五项固定不可改。",
    "themes[].colors 必须与 colorKeys 一一对应；currentTheme 必须是 themes 中某一项的 name。"
  ],
  "schema": "cxxcss-inking-config",
  "version": 1,
  "colorKeys": [
    "Background",
    "SurfaceWhite",
    "SurfaceLow",
    "SurfaceHigh",
    "SurfaceLowest",
    "Border",
    "Accent",
    "AccentHover",
    "TextPrimary",
    "TextSecondary",
    "TextDisabled",
    "TextOnAccent"
  ],
  "tags": [],
  "themes": [
    {
      "name": "ModernBrightPurple",
      "colors": {
        "Background": "FFFCFAF8",
        "SurfaceWhite": "FFFFFFFF",
        "SurfaceLow": "FFF3F1EF",
        "SurfaceHigh": "FFF8F6F4",
        "SurfaceLowest": "FFEBE9E6",
        "Border": "FFD1CDC8",
        "Accent": "FF9380C2",
        "AccentHover": "FFA28FD0",
        "TextPrimary": "FF1C1C1C",
        "TextSecondary": "FF585858",
        "TextDisabled": "FF888888",
        "TextOnAccent": "FFFFFFFF"
      }
    }
  ],
  "currentTheme": "ModernBrightPurple",
  "design": { "width": 1080, "height": 720 },
  "window": {
    "borderless": false,
    "transparent": false,
    "roundedCorners": false,
    "backdrop": "FF000000",
    "fullscreen": false,
    "alwaysOnTop": false
  },
  "zoomLevels": [],
  "projectAssetPath": "Asset",
  "assetPath": "Asset",
  "assetEncryption": "none"
}
```

### 3.1 字段表

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `$comment` | 否 | 字符串或字符串数组；本文件自己的注释，写回时保留 |
| `schema` | 建议 | 写了必须是 `"cxxcss-inking-config"` |
| `version` | 建议 | 写了必须是 `1` |
| `colorKeys` | 是 | 非空字符串数组；第一项必须是 `"Background"`；按 `ColorKey` 顺序排列；`Count` 哨兵不写 |
| `tags` | 否 | 字符串数组，缺省 `[]`；只列追加在原生 Tag 之后的项（`Window` / `Scene` / `Component` / `Field` / `Void` 固定，不写入这里） |
| `themes` | 是 | 非空数组；每项 `{ name, colors }`，顺序即 `ThemeKey` 顺序 |
| `themes[].name` | 是 | 主题名，必须是合法 C++ 标识符、非保留名、不重复 |
| `themes[].colors` | 是 | 对象，键必须与 `colorKeys` 完全一致（不多不少） |
| `themes[].colors.*` | 是 | 颜色字符串，8 位十六进制 `AARRGGBB`；也接受 6 位 `RRGGBB`（读取时自动补 `FF` 前缀并转大写） |
| `currentTheme` | 否 | 主题 `name`；缺省取 `themes[0].name`；写了必须存在于 `themes` |
| `design` | 否 | 缺省 `{ "width": 1080, "height": 720 }`；写了必须含 `width` / `height`，均为 `1–16384` 整数 |
| `window` | 否 | 缺省取默认值；只允许以下六个键 |
| `window.borderless` | 否 | 布尔，默认 `false` |
| `window.transparent` | 否 | 布尔，默认 `false` |
| `window.roundedCorners` | 否 | 布尔，默认 `false` |
| `window.backdrop` | 否 | `AARRGGBB` 颜色，默认 `"FF000000"` |
| `window.fullscreen` | 否 | 布尔，默认 `false` |
| `window.alwaysOnTop` | 否 | 布尔，默认 `false`；窗口是否总是置顶 |
| `zoomLevels` | 否 | 数字数组，缺省 `[]`；自定义缩放档位，每项必须在 `0.25–4.0` 之间；顺序任意、允许重复，生成时自动去重并升序排列 |
| `projectAssetPath` | 否 | 字符串，缺省 `"Asset"`；项目资源位置（基于项目的绝对路径）：相对路径相对 CXXCSS 文件夹解析，默认即 CXXCSS 下的 `Asset` 文件夹；也可填写用户显式指定的本机资源绝对路径（`/path`、`D:\path`、`\\server\share`）；空串等价于默认 `Asset`；仅供 Golden 后续使用，运行时项目不读取 |
| `assetPath` | 否 | 字符串，缺省 `"Asset"`；运行期资源目录，必须是相对路径（相对 exe 所在目录） |
| `assetEncryption` | 否 | 字符串，缺省 `"none"`；资源加密方式，只能从生成器支持的方式中选择（当前仅 `none`） |

### 3.2 校验分层

校验分两层，职责不要混：

1. **`project.js`（文档结构层）**
   - JSON 合法性、字段类型、必填项、未知字段；
   - `colorKeys` 首项必须 `Background`、不能有空名称；
   - `tags` 必须是字符串数组、不能有空名称；
   - `themes[].colors` 与 `colorKeys` 的键集合完全一致；
   - 颜色格式（6/8 位十六进制）、`currentTheme` 存在性、`design` 整数范围、`window` 布尔/颜色；
   - `zoomLevels` 必须是数字数组且每项在 `0.25–4.0` 之间；
   - `projectAssetPath` 必须为空（等价默认 `Asset`）、相对项目的路径或本机绝对路径，`assetPath` 必须为非空相对路径，二者不能含控制字符/换行；
   - `assetEncryption` 目前只能是 `"none"`。
2. **`generator.js`（C++ 语义层）**
   - 标识符合法性、C++ 关键字、保留名（`Background` / `Count`）、重名；
   - `tags` 追加项不能与原生五项（`Window` / `Scene` / `Component` / `Field` / `Void`）重名；
   - 至少一个主题；
   - 主题数量与 `kThemes` 对齐、颜色数组长度对齐；
   - `currentThemeIndex` 合法等。

两层都通过后，Golden 才允许保存与生成；任何一层报错都会：
- 在对应字段下方显示错误；
- 在预览区显示错误列表；
- 保留上一次有效代码预览（淡化显示）；
- 禁用保存与生成按钮。

### 3.3 注释与未知字段

- `$comment` 只允许出现在三份配置文档的顶层；字符串或字符串数组都行。
- 写回时三份文件的 `$comment` 各自保留；改一份不会动另外两份的注释。
- 未知字段一律报错，不静默忽略；每条错误带文件与字段路径（例如 `InkingConfig.json · themes[0].colors.Border`）。
- 不要把 `generate` 写进 `InkingConfig.json` 或 `AssetLibrary.json`，也不要把 InkingConfig 的字段写进 `config.json`。

## 4. `AssetLibrary.json`：资源库

`AssetLibrary.json` 是项目资源的唯一真相源，由 Golden 读取并生成 `src/asset/InkingAssetLibrary.cpp`
（完整生成契约见 `InkingAssetLibrary生成契约.md`）。

```json
{
  "$comment": [
    "资源库配置：由 Golden 读取并生成 src/asset/InkingAssetLibrary.cpp，是本项目资源的唯一真相源。",
    "assets[].assetId：不重复的资源编号（正整数；0 保留为无效）。",
    "assets[].name：相对资源根（Asset/）的路径，子文件夹以 / 分隔，如 Icon/inking-logo.png。",
    "assets[].remarks：资源备注，可为空字符串。"
  ],
  "schema": "cxxcss-asset-library",
  "version": 1,
  "assets": [
    {
      "assetId": 1,
      "name": "Icon/inking-logo.png",
      "remarks": "示例图标（Golden 默认提供）"
    }
  ]
}
```

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `$comment` | 否 | 字符串或字符串数组；资源库文件自己的注释，写回时保留 |
| `schema` | 建议 | 写了必须是 `"cxxcss-asset-library"` |
| `version` | 建议 | 写了必须是 `1` |
| `assets` | 否 | 数组，缺省视为 `[]`（空资源库） |
| `assets[].assetId` | 是 | 1–4294967295 的整数，不重复；`0` 保留为无效 |
| `assets[].name` | 是 | 相对 `Asset/` 的路径（子文件夹 + 文件名），不重复；不能以 `/`、`\` 或盘符开头，不能含空段、`.` / `..`、控制字符，不能以 `/` 结尾；写入 `\` 时读取归一为 `/` |
| `assets[].remarks` | 否 | 字符串，可为空串；不能含控制字符或换行 |

约定：

- 资源文件本体放在 `Asset/<name>`；导入资源时 Golden 会把文件复制到该位置并登记条目。
- 编号由 Golden 在导入时分配：现有最大 `assetId + 1`。
- 移除条目只从 JSON 移出登记，不删除 `Asset/` 里的文件。
- 只读模式下不能导入资源，但可查看与导出 `AssetLibrary.json`。
- 未知字段（顶层或条目内）一律报错；错误路径形如 `AssetLibrary.json · assets[0].name`。

## 5. 缺失文件时的行为

Golden 打开 CXXCSS 文件夹时：

| 情况 | 行为 |
| --- | --- |
| `config.json` 不存在 | 询问是否初始化：确认后写默认 `config.json`、默认 `InkingConfig.json`、默认 `AssetLibrary.json`，并创建 `Asset/` 与空的组件文件夹（Button / Panel / Label / Image / Text / Theme / Atlas） |
| `config.json` 存在但 `InkingConfig.json` 不存在 | 询问是否创建默认 `InkingConfig.json`；不确认则取消打开 |
| `AssetLibrary.json` 不存在 | 不报错，按空资源库（`assets: []`）打开；首次修改资源库或保存时创建该文件 |
| 任一文件读取/校验失败 | 显示错误页，列出带文件前缀的错误；可「重新读取」或「用默认配置覆盖」（可写模式，会清空 `AssetLibrary.json` 为默认空库） |
| 拒绝初始化/覆盖 | 不改动用户的任何文件；保持之前的页面状态 |

## 6. 生成到哪

- 头文件 `InkingConfig.h`：输出目录由 `config.json` 的 `generate.directory` 决定（默认 `../include`），完整路径 `<generate.directory>/InkingConfig.h`；
- 源文件 `InkingAssetLibrary.cpp`：输出目录由 `generate.sourceDirectory` 决定（默认 `../src/asset`），完整路径 `<generate.sourceDirectory>/InkingAssetLibrary.cpp`；
- 目录解释基准是 CXXCSS 文件夹（`../include` 表示 CXXCSS 同级的 `include/`）；
- 由于浏览器 File System Access 权限限制，从 CXXCSS 文件夹句柄无法直接写到外部目录，
  需要用户在页面里分别绑定输出目录（见 `使用与验收.md`）。
