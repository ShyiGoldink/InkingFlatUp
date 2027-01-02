# InkingConfig.h 生成契约

`Golden/ProtoWeb/core/config-generator.js` 的产物是 `include/InkingConfig.h`。这份文档是生成器的
对外契约；改生成格式、字段或校验规则前先对照这一页。

## 1. 文件骨架

生成文件固定长这样（以默认配置为例，节选）：

```cpp
// InkingFlatUp
#pragma once

enum class Tag : unsigned int {
    Window = 0,
    Scene,
    Component,
    Field,
    Void,
};

static_assert(sizeof(unsigned int) >= 4,
              "InkingConfig 需要至少 32 位的 unsigned int 承载 AARRGGBB");

enum class ColorKey : unsigned int {
    Background = 0,
    SurfaceWhite,
    ...
    TextOnAccent,
    Count,
};

enum class ThemeKey : unsigned int {
    ModernBrightPurple = 0,
    Count,
};

enum class EncryptionMethod : unsigned int {
    None = 0,
    Count,
};

struct InkingTheme {
    ThemeKey name;
    unsigned int colors[static_cast<unsigned int>(ColorKey::Count)];
};

class InkingConfig {
public:
    static unsigned int Color(ColorKey key) noexcept;
    static const InkingTheme& CurrentTheme() noexcept;
    static ThemeKey CurrentThemeKey() noexcept;
    static bool SwitchTheme(ThemeKey key) noexcept;

    static constexpr bool Borderless() noexcept;
    static constexpr bool Transparent() noexcept;
    static constexpr bool RoundedCorners() noexcept;
    static unsigned int Background() noexcept;
    static constexpr unsigned int Backdrop() noexcept;
    static constexpr bool IsFullScreen() noexcept;
    static constexpr bool AlwaysOnTop() noexcept;
    static constexpr int GetDesignWidth() noexcept;
    static constexpr int GetDesignHeight() noexcept;
    static constexpr const char* StartupScene() noexcept;
    static constexpr const float* ZoomLevels() noexcept;
    static constexpr unsigned int ZoomLevelCount() noexcept;
    static constexpr const char* ProjectAssetPath() noexcept;
    static constexpr const char* AssetPath() noexcept;
    static constexpr EncryptionMethod AssetEncryption() noexcept;

private:
    static constexpr InkingTheme _kThemes[] = { ... };
    static_assert(sizeof(_kThemes) / sizeof(_kThemes[0]) ==
                      static_cast<unsigned int>(ThemeKey::Count),
                  "kThemes 项数与 ThemeKey 不一致");

    inline static unsigned int _currentTheme = 0;
    static constexpr bool _borderless = false;
    static constexpr bool _transparent = false;
    static constexpr bool _roundedCorners = false;
    static constexpr unsigned int _backdrop = 0xFF000000u;
    static constexpr bool _isFullScreen = false;
    static constexpr bool _alwaysOnTop = false;
    static constexpr int _designWidth = 1080;
    static constexpr int _designHeight = 720;
    static constexpr const char* _startupScene = "MainScene";
    static constexpr float _zoomLevels[1] = {0.0f};
    static constexpr unsigned int _zoomLevelCount = 0;
    static constexpr const char* _projectAssetPath = "Asset";
    static constexpr const char* _assetPath = "Asset";
    static constexpr EncryptionMethod _assetEncryption = EncryptionMethod::None;
};
```

硬性约定：

- 第一行固定 `// InkingFlatUp`；**除此之外生成文件不带任何注释**（原文件里的中文说明注释不会生成）。
- `#pragma once` 必须在顶部；`static_assert(sizeof(unsigned int) >= 4, ...)` 的文案保持：
  `"InkingConfig 需要至少 32 位的 unsigned int 承载 AARRGGBB"`。
- 不依赖标准库头文件（无 `<array>` / `<cstddef>` / `<cstdint>`），颜色与下标都用内建 `unsigned int`。
- 私有成员下划线前缀与公开 getter 一一对应：
  `_kThemes` / `_currentTheme` / `_borderless` / `_transparent` / `_roundedCorners` /
  `_backdrop` / `_isFullScreen` / `_alwaysOnTop` / `_designWidth` / `_designHeight` /
  `_startupScene` / `_zoomLevels` / `_zoomLevelCount` / `_projectAssetPath` / `_assetPath` / `_assetEncryption`。
- 颜色字面量格式固定 `0xAARRGGBBu`（8 位大写十六进制 + `u`）。
- 设计尺寸是十进制 `int` 字面量，不加后缀。
- 布尔配置写成小写 `true` / `false`。
- 缩放档位浮点字面量固定带 `.0` 或小数位并以 `f` 结尾（如 `0.25f`、`1.0f`、`4.0f`）。
- `zoomLevels` 为空或省略时固定生成
  `static constexpr float _zoomLevels[1] = {0.0f};` 与 `static constexpr unsigned int _zoomLevelCount = 0;`（`count = 0` 表示未填写，数组仅为标准要求的非零占位）。
- 填写了档位时，先按数值去重再升序排序，生成 `_zoomLevels[N]`（`N = 去重后数量`）与 `_zoomLevelCount = N`。
- 资源路径以 C++ 普通字符串字面量生成：反斜杠与双引号会转义（如输入 `D:\Assets`，生成 `_projectAssetPath = "D:\\Assets";`），不能含控制字符/换行。
- `startupScene` 同样以 C++ 普通字符串字面量生成（反斜杠与双引号转义），语义是默认场景名：`InkingWindow::Show` / `Open` 未显式传场景时渲染该场景；默认 `"MainScene"`，空串或仅空白按校验错误拒绝。
- `projectAssetPath` 默认为 `"Asset"`，语义是 CXXCSS 下的 `Asset` 文件夹（相对项目解析）；也允许显式写相对项目的路径或本机绝对路径，生成时原样输出；空串按默认 `Asset` 生成。该值仅供 Golden 后续使用，运行时项目不读取。
- `assetEncryption` 映射到 `EncryptionMethod` 枚举（当前仅 `none` → `EncryptionMethod::None`）；`EncryptionMethod` 固定 `None = 0`、`Count` 为哨兵。
- `Tag` 枚举紧跟在 `#pragma once` 之后、`static_assert` 之前；原生五项
  `Window = 0, Scene, Component, Field, Void` 固定不动，追加项依次排在 `Void` 之后（值从 5 开始）。
  `Tag` 没有 `Count` 哨兵。

## 2. 公开 API（不可少、不改签名）

| 方法 | 行为 |
| --- | --- |
| `Color(ColorKey)` | 返回当前主题（`_currentTheme`）指定颜色键的值 |
| `CurrentTheme()` | 返回当前 `InkingTheme` 引用 |
| `CurrentThemeKey()` | 返回当前主题的 `ThemeKey` |
| `SwitchTheme(ThemeKey)` | 下标越界（含 `ThemeKey::Count`）不改状态返回 `false`，否则改 `_currentTheme` 返回 `true` |
| `Borderless()` | 返回 `_borderless` |
| `Transparent()` | 返回 `_transparent` |
| `RoundedCorners()` | 返回 `_roundedCorners` |
| `Background()` | 等价 `Color(ColorKey::Background)` |
| `Backdrop()` | 返回 `_backdrop` |
| `IsFullScreen()` | 返回 `_isFullScreen` |
| `AlwaysOnTop()` | 返回 `_alwaysOnTop` |
| `GetDesignWidth()` | 返回 `_designWidth` |
| `GetDesignHeight()` | 返回 `_designHeight` |
| `StartupScene()` | 返回 `_startupScene`（默认场景名，`Show` / `Open` 未显式传场景时使用；默认 `"MainScene"`） |
| `ZoomLevels()` | 返回 `_zoomLevels` 首地址；`ZoomLevelCount() == 0` 时内容无意义（占位 `0.0f`） |
| `ZoomLevelCount()` | 返回 `_zoomLevelCount`（去重排序后的档位数量） |
| `ProjectAssetPath()` | 返回 `_projectAssetPath`（项目资源位置，默认 `"Asset"` 即 CXXCSS 下的 Asset 文件夹；相对路径相对项目解析，也可为本机绝对路径；仅供 Golden 等工具使用，运行时项目不读） |
| `AssetPath()` | 返回 `_assetPath`（相对 exe 目录的运行期资源目录，默认 `"Asset"`） |
| `AssetEncryption()` | 返回 `_assetEncryption`（资源加密方式，当前为 `EncryptionMethod::None`） |

说明：

- `Borderless` / `Transparent` / `RoundedCorners` / `Backdrop` / `IsFullScreen` /
  `AlwaysOnTop` / `GetDesignWidth` / `GetDesignHeight` / `StartupScene` / `ZoomLevels` /
  `ZoomLevelCount` / `ProjectAssetPath` / `AssetPath` / `AssetEncryption`
  为 `constexpr` + `noexcept`，可直接用于 `static_assert`；
  `Color` / `CurrentTheme` / `CurrentThemeKey` / `Background` 可运行期调用且为 `noexcept`；
  `SwitchTheme` 是运行期唯一写入口（`noexcept`，非 `constexpr`）。
- `_currentTheme` 初始化为配置中选择的初始主题下标（常数初始化，不用运行期构造）；
  `Color` / `CurrentTheme` / `CurrentThemeKey` 本身不做越界检查，唯一写入口是 `SwitchTheme`。

## 3. 枚举与主题联动

- `Tag`（只允许向后追加，不允许改动原生内容）：
  - 原生五项固定：`Window = 0`、`Scene`、`Component`、`Field`、`Void`（值 0–4）；
  - `InkingConfig.json` 的 `tags` 只列追加项，按数组顺序接在 `Void` 之后生成（值从 5 递增）；
  - 不需要追加时 `tags` 可为空数组或省略，只生成原生五项；
  - 追加项不能与原生五项或彼此重名，不能是 C++ 关键字或非法标识符。
- `ColorKey`：
  - `Background = 0` 固定第一；
  - 中间是 `InkingConfig.json` 的 `colorKeys`（去掉首项 `Background` 后的顺序）；
  - `Count` 固定最后，值等于真实颜色数量 = `colorKeys.length`（含 `Background`）。
- `ThemeKey`：
  - 按 `InkingConfig.json` 的 `themes` 数组顺序生成；
  - 第一项显式 `= 0`；`Count` 固定最后。
- `InkingTheme::colors` 数组长度绑定 `static_cast<unsigned int>(ColorKey::Count)`；
  `_kThemes` 每一项按 `ColorKey` 顺序写入颜色值，并与 `ThemeKey` 一一对应。
- 类内 `static_assert` 校验 `_kThemes` 项数等于 `ThemeKey::Count`。
- 生成前由 `core/project-document.js` 保证每个 theme 的 `colors` 键集合与 `colorKeys` 完全一致，由
  `core/config-generator.js` 再校验一次长度与索引。

## 4. 默认值（与仓库 `CXXCSS/` 样例一致）

| 配置 | 默认值 |
| --- | --- |
| 原生 `Tag` | `Window = 0`、`Scene`、`Component`、`Field`、`Void`（不可改） |
| 追加 `Tag` | 无（`tags: []`） |
| `ColorKey` 中间键 | `SurfaceWhite`、`SurfaceLow`、`SurfaceHigh`、`SurfaceLowest`、`Border`、`Accent`、`AccentHover`、`TextPrimary`、`TextSecondary`、`TextDisabled`、`TextOnAccent` |
| `ThemeKey` | `ModernBrightPurple`（`_currentTheme = 0`） |
| 默认主题颜色 | `Background FFFCFAF8` / `SurfaceWhite FFFFFFFF` / `SurfaceLow FFF3F1EF` / `SurfaceHigh FFF8F6F4` / `SurfaceLowest FFEBE9E6` / `Border FFD1CDC8` / `Accent FF9380C2` / `AccentHover FFA28FD0` / `TextPrimary FF1C1C1C` / `TextSecondary FF585858` / `TextDisabled FF888888` / `TextOnAccent FFFFFFFF` |
| 设计尺寸 | `1080 × 720` |
| 默认场景 | `startupScene="MainScene"`（`_startupScene = "MainScene"`） |
| 窗口 | `borderless=false`、`transparent=false`、`roundedCorners=false`、`backdrop=0xFF000000u`、`isFullScreen=false`、`alwaysOnTop=false` |
| 缩放档位 | 无（`zoomLevels: []`）→ `_zoomLevels[1] = {0.0f}`、`_zoomLevelCount = 0` |
| 资源路径 | `projectAssetPath="Asset"`（`_projectAssetPath = "Asset"`，即 CXXCSS 下的 Asset 文件夹）、`assetPath="Asset"`（`_assetPath = "Asset"`） |
| 资源加密 | `assetEncryption="none"` → `EncryptionMethod _assetEncryption = EncryptionMethod::None`（枚举固定，用户不能新增加密方式） |
| 输出位置 | `CXXCSS/config.json` → `generate.directory = "../include"`，文件名 `InkingConfig.h` |

## 5. 生成前校验清单

`core/config-generator.js` 会逐项拒绝：

**标识符与命名（`ColorKey`、`ThemeKey`、`Tag`）**
- 非空、C++ 标识符（ASCII 字母/下划线开头，仅字母数字下划线）；
- 不能是 C++ 关键字（含 alternative tokens，如 `and` / `or` / `not` 等）；
- `ColorKey` 不能叫 `Background` 或 `Count`；`ThemeKey` 不能叫 `Count`；
- `tags` 追加项不能叫原生五项（`Window` / `Scene` / `Component` / `Field` / `Void`）；
- 各自枚举内不能重名。

**主题与颜色**
- 至少保留 1 个主题；
- 每个主题颜色数组长度 = JSON `colorKeys.length`（`Background` + 中间键）；
- 每个色值必须是 AARRGGBB 格式（6 位 RGB 读取时补 `FF`）。

**运行配置**
- `currentThemeIndex` 必须在 `[0, themes.length - 1]`；
- `borderless` / `transparent` / `roundedCorners` / `isFullScreen` / `alwaysOnTop` 必须是布尔；
- `backdrop` 必须是合法颜色；
- `designWidth` / `designHeight` 必须是 `1–16384` 的整数；
- `startupScene` 必须是非空字符串，不能含控制字符/换行（缺省按默认 `MainScene` 生成）；
- `zoomLevels` 必须是数组，每项必须是 `0.25–4.0` 之间的数字（顺序任意、允许重复，生成时去重升序）；
- `projectAssetPath` 必须是字符串，空串按默认 `Asset` 生成；非空时必须是相对项目的路径（如 `Asset`、`Res/Assets`）或本机绝对路径（POSIX `/…`、Windows `D:\…` 或 UNC `\\server\share`），不能含控制字符/换行；默认值 `Asset` 即 CXXCSS 下的 Asset 文件夹；
- `assetPath` 必须是非空相对路径（不能以 `/`、`\` 或盘符开头），不能含控制字符/换行；
- `assetEncryption` 必须是加密方式枚举中列出的 id（当前仅 `none`），用户不能自定义枚举内容。

**额外一层（UI 表单）**
- 色值输入框支持 6 位或 8 位（可带 `#` / `0x` / 末尾 `u`），失焦规范化为 8 位大写；
- 设计尺寸只收纯数字字符串并限制 `1–16384`，非法值失焦回退到上次有效值；
- 缩放档位只收十进制数字，限制 `0.25–4.0`，非法值失焦回退到上次有效值；
- 资源路径输入失焦自动去首尾空格，`ProjectAssetPath` 留空回填默认 `Asset`；`AssetPath` 空白或 `ProjectAssetPath` 为畸形盘符路径会被校验拦截；
- 加密方式用下拉选择，选项来自生成器支持的 `ENCRYPTION_METHODS`（当前仅 `none`）；
- 名称失焦自动去首尾空格；
- 生成目录（`config.json`）非空且不含控制字符/换行。

所有校验错误在 `build(spec)` 中带 `path` 返回；`app/config-model.js` 的 `mapErrorPath` 将其映射回
表单字段的 `data-path`（例如 `colorKeys[3]` → `colorKey:<id>`、`themes[1].name` → `theme:<id>`、
`tags[0]` → `tag:<id>`、`zoomLevels[0]` → `zoomLevel:<id>`；`projectAssetPath` / `assetPath` / `assetEncryption` 原样映射到同名字段）。

## 6. 验证方式

改动生成器或配置 schema 后至少做两步：

1. **纯生成检查**（Node）：

   ```bash
   cd Golden/ProtoWeb
   for f in core/*.js app/*.js; do node --check "$f"; done
   node -e '
   const fs=require("fs"), P=require("./core/project-document.js"), G=require("./core/config-generator.js");
   const pv=P.projectDocumentToView(P.parseProjectDocument(fs.readFileSync("../../CXXCSS/config.json","utf8")).doc);
   const tv=P.inkingDocumentToView(P.parseInkingConfigDocument(fs.readFileSync("../../CXXCSS/InkingConfig.json","utf8")).doc);
   const spec={
     colorKeys: tv.colorKeys.slice(1),
     tags: tv.tags,
     themes: tv.themes.map(t=>({ name:t.name, colors:tv.colorKeys.map(k=>t.colors[k]) })),
     currentThemeIndex: Math.max(0, tv.themes.findIndex(t=>t.name===tv.currentTheme)),
     borderless: tv.window.borderless, transparent: tv.window.transparent,
     roundedCorners: tv.window.roundedCorners, backdrop: tv.window.backdrop,
     isFullScreen: tv.window.fullscreen, alwaysOnTop: tv.window.alwaysOnTop,
     designWidth: tv.design.width, designHeight: tv.design.height,
     startupScene: tv.startupScene,
     zoomLevels: tv.zoomLevels,
     projectAssetPath: tv.projectAssetPath, assetPath: tv.assetPath,
     assetEncryption: tv.assetEncryption
   };
   const r=G.build(spec); if(!r.ok) throw new Error(JSON.stringify(r.errors));
   fs.mkdirSync("/tmp/inkprobe", { recursive: true });
   fs.writeFileSync("/tmp/inkprobe/InkingConfig.h", r.code);
   console.log("generated", pv.generateDirectory, r.code.split("\n").length, "lines");
   '
   ```

2. **C++ 严格门**（与仓库 `inking_strict` 同 flag）：

   ```bash
   cat > /tmp/inkprobe/probe.cpp <<'EOF'
   #include "InkingConfig.h"
   int main() {
       using C = InkingConfig;
       static_assert(static_cast<unsigned int>(Tag::Window) == 0);
       static_assert(static_cast<unsigned int>(Tag::Scene) == 1);
       static_assert(static_cast<unsigned int>(Tag::Component) == 2);
       static_assert(static_cast<unsigned int>(Tag::Field) == 3);
       static_assert(static_cast<unsigned int>(Tag::Void) == 4);
       static_assert(C::GetDesignWidth() == 1080);
       static_assert(C::GetDesignHeight() == 720);
       static_assert(!C::Borderless() && !C::Transparent());
       static_assert(!C::AlwaysOnTop());
       static_assert(C::ZoomLevelCount() == 0);
       static_assert(C::AssetEncryption() == EncryptionMethod::None);
       return C::SwitchTheme(ThemeKey::ModernBrightPurple) ? 0 : 1;
   }
   EOF
   g++ -std=c++20 -O0 -Wall -Wextra -Wpedantic -Wshadow -Wcast-qual \
       -Wuseless-cast -Werror -I/tmp/inkprobe \
       /tmp/inkprobe/probe.cpp -o /tmp/inkprobe/probe && /tmp/inkprobe/probe
   ```

   建议同时用边界配置检查：多主题 / 0 个中间颜色键 / 追加多个 Tag / 全开布尔选项 / 带 alpha 的 `backdrop` /
无档位与多档位（含重复、乱序，检查生成后升序去重且 `_zoomLevels[N]`、`_zoomLevelCount` 对齐）/
资源路径（默认 `Asset`、相对项目路径、空串归一、Windows 反斜杠转义、绝对路径）/ 加密方式只允许 `none`。

## 7. 手改生成物的边界

- `CXXCSS/InkingConfig.json` 是唯一配置源；`InkingConfig.h` 会被整文件覆盖，手改会丢失。
- 若必须手改生成物，至少保持：公开方法签名、枚举顺序、`_kThemes` 与 `ThemeKey::Count` 的
  `static_assert` 引用一致（数组名与断言里的名字必须同为 `_kThemes`）。
- 生成器产出的文件不含注释；是否在生成物中保留注释由本契约决定，不要在别处另加一套说明。
