# InkingAssetLibrary.cpp 生成契约

`Golden/ProtoWeb/core/asset-generator.js` 的产物是 `src/asset/InkingAssetLibrary.cpp`。
这份文档是资源库生成器的对外契约；改生成格式、字段或校验规则前先对照这一页。

## 1. 数据源：`CXXCSS/AssetLibrary.json`

`AssetLibrary.json` 是项目资源的**唯一真相源**（schema `cxxcss-asset-library`，version `1`）。

```json
{
  "$comment": [
    "资源库配置：由 Golden 读取并生成 src/asset/InkingAssetLibrary.cpp，是本项目资源的唯一真相源。",
    "assets[].assetId：不重复的资源编号（正整数；0 保留为无效）。",
    "assets[].name：相对资源根（Asset/）的路径，子文件夹以 / 分隔，如 Icon/inking-logo.png。",
    "assets[].remarks：资源备注，可为空字符串。",
    "编号 1（Icon/inking-logo.png）与编号 2（Font/LXGWWenKaiLite-Regular.ttf）是 Golden 默认资源，不可改动或移除。"
  ],
  "schema": "cxxcss-asset-library",
  "version": 1,
  "assets": [
    {
      "assetId": 1,
      "name": "Icon/inking-logo.png",
      "remarks": "示例图标（Golden 默认提供）"
    },
    {
      "assetId": 2,
      "name": "Font/LXGWWenKaiLite-Regular.ttf",
      "remarks": "项目默认字体（LXGW WenKai Lite）"
    }
  ]
}
```

字段规则：

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `$comment` | 否 | 字符串或字符串数组；写回时原样保留 |
| `schema` | 建议 | 写了必须是 `"cxxcss-asset-library"` |
| `version` | 建议 | 写了必须是 `1` |
| `assets` | 否 | 数组，缺省视为 `[]`；但必须包含两个默认资源（见下），否则校验报错 |
| `assets[].assetId` | 是 | 1–4294967295 的整数，不重复；`0` 保留为无效 |
| `assets[].name` | 是 | 相对资源根（`Asset/`）的路径，不重复；子文件夹以 `/` 分隔（写入 `\` 时读取归一为 `/`）；不能以 `/`、`\` 或盘符开头，不能包含空段（`//`）、`.`、`..`、控制字符；末尾不能是 `/` |
| `assets[].remarks` | 否 | 字符串，可为空串（缺省 `""`）；不能包含控制字符或换行 |
| `assets[].atlasAssetId` | 否 | 整数，缺省 `0`；`0` 表示独立文件资源（含图集大图本身）；非 `0` 表示图集子图，指向所属图集页条目的 `assetId`（目标必须存在、必须是独立资源、不能指向自己） |
| `assets[].atlasX` / `atlasY` | 条件 | 图集子图必填，`0–2147483647` 整数（frame 的 x / y）；独立资源必须省略或为 `0` |
| `assets[].atlasW` / `atlasH` | 条件 | 图集子图必填，`1–2147483647` 整数（frame 的 w / h）；独立资源必须省略或为 `0` |

补充：

- 顶层只允许 `$comment` / `schema` / `version` / `assets`，条目内只允许 `assetId` / `name` / `remarks` / `atlasAssetId` / `atlasX` / `atlasY` / `atlasW` / `atlasH`；未知字段一律报错。
- **图集大图**是一条普通资源条目（`atlasAssetId = 0`，示例 `name = "Atlas/ui_atlas.png"` 对应 `Asset/Atlas/ui_atlas.png`）。
- **图集子图**是一类逻辑条目：`name` 仅作唯一逻辑名（不要求对应磁盘文件），`atlasAssetId` 指向图集页条目的 `assetId`，`atlasX/Y/W/H` 是子图在图集页里的像素矩形（TexturePacker frame 的 x/y/w/h）。子图不单独占文件，运行时由 `InkingLoadImageAsset` / `InkingPaintImageByAssetId` 按矩形从图集页裁剪。
- **禁止套娃与自指**：`atlasAssetId` 不能等于自身 `assetId`，不能指向另一个 `atlasAssetId != 0` 的条目，也不能指向不存在的编号；两个默认资源不能作为子图（`atlasAssetId` 必须为 0 或不写）。
- **TexturePacker 开关拦截（仅导入阶段）**：帧带 `"rotated": true` 或 `"trimmed": true` 时 Golden 整份拒绝导入，并提示在 TexturePacker 导出设置里关闭 Rotate（旋转）与 Trim（裁剪透明边）后重新导出；`AssetLibrary.json` 不保存这两个标记。
- **默认资源锁定**：`assets` 必须包含两个 Golden 默认资源，且编号 / 名称 / 备注与上表完全一致（编号 1 = 示例图标、编号 2 = 项目默认字体）；缺任一项、改编号、改名称或改备注都会被 `core/project-document.js` 与 `core/asset-generator.js` 各自拒绝。
- 编号由 Golden 导入时分配：`现有最大 assetId + 1`，不重复、不复用已移除的编号（取当前最大值）；默认资源占 1、2。
- 资源文件本体位于 `Asset/<name>`（即 `CXXCSS/Asset/` 下的相对路径）。
- 资源的运行期根目录来自 `InkingConfig::AssetPath()`（相对 exe 目录，默认 `Asset`），与 `projectAssetPath` 无关。

## 2. 生成物骨架

以仓库样例（两项资源：图标 + 默认字体）为例，生成文件固定长这样：

```cpp
//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp
#include <asset/InkingAssetManager.h>

#include <vector>

void InkingAssetManager::RegisterAllAssets() {
    //每项 {资源编号, 资源名称, 资源备注[, 图集资源编号, 图集X, 图集Y, 图集W, 图集H]}
    const std::vector<InkingAssetEntry> entries = {
        {1, "Icon/inking-logo.png", "示例图标（Golden 默认提供）"},
        {2, "Font/LXGWWenKaiLite-Regular.ttf", "项目默认字体（LXGW WenKai Lite）"},
        {3, "Atlas/ui_atlas.png", "主界面图集"},
        {4, "btn_ok.png", "主界面图集", 3, 0, 0, 32, 16},
    };
    for (const InkingAssetEntry& entry : entries) {
        RegisterAsset(entry);
    }
    RegisterMyAssets();
}
```

硬性约定：

- 第一行固定 `//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp`；
- 只 `#include <asset/InkingAssetManager.h>` 与 `<vector>`（`std::uint32_t` / `std::string` 由 manager 头引入）；
- 按 `assets` 数组顺序逐条生成，分两种写法：
  - 独立资源（`atlasAssetId == 0` 或省略）：`{assetId, "name", "remarks"},`（三字段，`InkingAssetEntry` 其余成员用默认值 0）；
  - 图集子图（`atlasAssetId != 0`）：`{assetId, "name", "remarks", atlasAssetId, atlasX, atlasY, atlasW, atlasH},`（八字段，顺序对齐 `InkingAssetEntry` 的聚合初始化顺序）；
- `assetId` / `atlasAssetId` / 坐标写十进制整数（无后缀）；`name` / `remarks` 以 C++ 普通字符串字面量生成，`\`、`"`、`\n`、`\r`、`\t` 转义；
- 仅含两个默认资源时（`entries` 有 2 项）正常生成；`generateCode` 保留空 `entries` 模板（`const std::vector<InkingAssetEntry> entries = {\n    };`），但 `validateSpec` / `build` 会因缺少默认资源拒绝空库；
- 末尾固定 `RegisterMyAssets();`，保留手写扩展入口（`src/asset/MyAssetLibrary.cpp`）。

## 3. 输出路径

- 输出目录由 `config.json` 的 `generate.sourceDirectory` 决定（默认 `../src/asset`，相对 CXXCSS 文件夹解释）；
- 生成文件名固定 `InkingAssetLibrary.cpp`，完整输出路径显示为 `<generate.sourceDirectory>/InkingAssetLibrary.cpp`；
- 与 `generate.directory`（`InkingConfig.h` 的输出目录，默认 `../include`）分开；
- 由于浏览器 File System Access 权限限制，输出目录在页面里单独绑定一次（会话级）。

## 4. 运行时如何用（Golden 只负责登记）

- `InkingAssetManager::init()` 先解析资源根（`InkingConfig::AssetPath()`，相对 exe；绝对路径原样），再调用 `RegisterAllAssets()`；
- `RegisterAsset` 忽略 `assetId == 0`，重复编号后注册的覆盖先注册的并告警；
- `ResolveAssetPath(id)` / `OpenAsset(id)` 使用 `资源根 + "/" + name`（反斜杠归一为 `/`）；
- 未登记的 id 在 `ResolveAssetPath` 返回空串、`OpenAsset` 返回 `nullptr`。

## 5. Golden 侧导入规则

在 Golden 侧栏点击 `Asset/`（或 `AssetLibrary.json`）进入资源库视图：

1. 可填「子文件夹」（可选，如 `Icon`）与「备注」（可选，导入后可逐条修改）；
2. 点击「导入资源」选择文件（支持多选）；
3. 对每个文件：
   - `name = 子文件夹 + "/" + 文件名`（未填子文件夹时为 `文件名`）；
   - 分配 `assetId = 现有最大值 + 1`；
   - 把文件内容写入 `Asset/<子文件夹>/<文件名>`（必要时创建子文件夹）；
   - 同名资源已登记时跳过并在提示中列出；
   - 追加条目并写回 `AssetLibrary.json`（500ms 防抖，只写该文件）；
4. 列表里默认资源（编号 1、2）行带「默认」标识，备注只读、移除按钮禁用且逻辑层双重拦截；其余条目的备注可直接编辑；「移除」只从 JSON 移出登记，不删除 `Asset/` 里的文件；
5. 点资源行的「查看」按 `name` 读取 `Asset/<name>` 做预览：
   - 图片扩展名（`png/jpg/jpeg/gif/webp/bmp/svg/ico/avif`）用 `URL.createObjectURL(file)` 显示缩略图，并显示文件大小与像素尺寸；
   - 非图片显示文件大小/类型、说明文字与下载链接（`download` 为文件名）；
   - 文件不存在（`NotFoundError` 或 fallback 中找不到）提示「找不到资源文件：Asset/<name>」；
   - 只读（fallback）模式从已选文件集合中读取同名 `Asset/...` 文件，同样可预览；
   - 「关闭」、切换视图或移除当前条目时释放 object URL；
6. 只读模式下不可导入（导入按钮禁用），但仍可查看与（导出时）导出 `AssetLibrary.json`。

### 5.1 图集导入（TexturePacker JSON + 大图）

在资源库视图的「导入图集」面板里：

1. 分别选择 TexturePacker 导出的 JSON（支持 JSON Hash 与 JSON Array 两种格式）和对应的大图文件；
   - 帧带 `"rotated": true` 或 `"trimmed": true` 时整份导入被拒绝，错误信息会点名帧并提示在 TexturePacker 导出设置里关闭 **Rotate（旋转）** / **Trim（裁剪透明边）** 后重新导出；
   - `frame` 的 `x/y` 必须是非负整数、`w/h` 必须是正整数；若 JSON 带 `meta.size` 或大图是 PNG/GIF，会用两者校验矩形越界与图片/JSON 是否配套（`meta.size` 与实际图片尺寸不一致直接拒绝）。
2. 面板显示大图预览（覆盖所有 frame 矩形）与帧列表：
   - 点击预览上的矩形或列表里的复选框切换是否导入该子图；
   - 每行名称直接来自帧名，可编辑；名称必须唯一（与已有资源及本次其它子图都不能重复），撞名时默认自动加 `_2`、`_3` 后缀；重复或不合法时行内标红并禁用导入；
   - 可填图集子文件夹（默认 `Atlas`，可留空表示 `Asset/` 根）和统一备注。
3. 点击「导入 N 个子图」后：
   - 大图文件写入 `Asset/<子文件夹>/<图片文件名>`；
   - 追加一条图集页条目（`atlasAssetId = 0`，`name = <子文件夹>/<图片文件名>`），随后按帧顺序追加每条选中子图（新 `assetId`、`name = 子图名`、`atlasAssetId = 图集页 assetId`、`atlasX/Y/W/H = frame x/y/w/h`）；备注用面板里的统一备注（之后可逐条改）；
   - 写回 `AssetLibrary.json`（500ms 防抖，只写该文件）。
4. 列表里图集页条目带「图集 · N」标记；子图条目缩进并显示所属图集与矩形；
   - 「移除」图集页会二次确认并一并移除其下所有子图登记（不删除大图文件）；移除单个子图只删该条登记；
   - 子图「查看」显示从图集页裁剪出的缩略图与矩形、图集页编号/名称信息；图集页「查看」仍显示整张图。

## 6. 生成前校验清单

`core/asset-generator.js` 会逐项拒绝（与 `core/project-document.js` 的文档校验各自独立复核）：

- `assets` 不是数组；
- 条目不是对象；
- `assetId` 非 1–4294967295 整数，或与前面条目重复；
- `name` 为空、含控制字符、以 `/` 或盘符开头、以 `/` 结尾、含空段、含 `.`/`..` 段，或与前面条目重名（归一化后比较）；
- `remarks` 不是字符串或含控制字符/换行；
- 缺少任一默认资源（编号 1 `Icon/inking-logo.png` / 编号 2 `Font/LXGWWenKaiLite-Regular.ttf`），或默认资源的编号/名称/备注被改动（路径为 `assets` 或 `assets[i].assetId|name|remarks`）；默认资源也不能设为图集子图；
- `atlasAssetId` 不是整数或超出 `0–4294967295`；图集子图缺 `atlasX/Y/W/H` 或坐标类型/范围非法（x/y ≥ 0、w/h > 0、上限 2147483647）；独立资源填了非零图集坐标；
- `atlasAssetId` 等于自身 `assetId`（自指）；指向的条目不存在；指向的条目本身也是图集子图（嵌套）。

所有错误以 `assets[i].<field>` 路径返回；`app/asset-model.js` 的 `mapAssetErrorPath` 映射为行内错误 `asset:<key>`（由 `app/asset-controller.js` 渲染）。

## 7. 验证方式

1. Node 语法与生成检查：

   ```bash
   cd Golden/ProtoWeb
   for f in core/*.js app/*.js; do node --check "$f"; done
   node -e '
   const fs=require("fs"), P=require("./core/project-document.js"), A=require("./core/asset-generator.js");
   const parsed=P.parseAssetLibraryDocument(fs.readFileSync("../../CXXCSS/AssetLibrary.json","utf8"));
   if(!parsed.ok) throw new Error(JSON.stringify(parsed.errors));
   const r=A.build({assets:P.assetLibraryDocumentToView(parsed.doc).assets});
   if(!r.ok) throw new Error(JSON.stringify(r.errors));
   if(r.code!==fs.readFileSync("../../src/asset/InkingAssetLibrary.cpp","utf8"))
     throw new Error("生成物与仓库 InkingAssetLibrary.cpp 不一致");
   console.log("asset generator OK");
   '
   ```

2. C++ 严格告警门（语法检查即可，链接还需 InkingAssetManager.cpp + SDL3）：

   ```bash
   g++ -std=c++20 -fsyntax-only -Wall -Wextra -Wpedantic -Wshadow -Wcast-qual \
       -Wuseless-cast -Werror -Iinclude src/asset/InkingAssetLibrary.cpp
   ```

   含图集子图的生成物也走同一道门：`{id, "name", "remarks", atlasAssetId, x, y, w, h}` 必须能按
   `InkingAssetEntry` 的聚合初始化顺序通过 `-Wextra`（缺省字段用默认值 0，不报 `-Wmissing-field-initializers`）。
