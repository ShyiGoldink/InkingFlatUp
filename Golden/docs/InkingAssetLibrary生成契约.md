# InkingAssetLibrary.cpp 生成契约

`Golden/ProtoWeb/asset-generator.js` 的产物是 `src/asset/InkingAssetLibrary.cpp`。
这份文档是资源库生成器的对外契约；改生成格式、字段或校验规则前先对照这一页。

## 1. 数据源：`CXXCSS/AssetLibrary.json`

`AssetLibrary.json` 是项目资源的**唯一真相源**（schema `cxxcss-asset-library`，version `1`）。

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

字段规则：

| 字段 | 必填 | 说明 |
| --- | --- | --- |
| `$comment` | 否 | 字符串或字符串数组；写回时原样保留 |
| `schema` | 建议 | 写了必须是 `"cxxcss-asset-library"` |
| `version` | 建议 | 写了必须是 `1` |
| `assets` | 否 | 数组，缺省视为 `[]`（空库） |
| `assets[].assetId` | 是 | 1–4294967295 的整数，不重复；`0` 保留为无效 |
| `assets[].name` | 是 | 相对资源根（`Asset/`）的路径，不重复；子文件夹以 `/` 分隔（写入 `\` 时读取归一为 `/`）；不能以 `/`、`\` 或盘符开头，不能包含空段（`//`）、`.`、`..`、控制字符；末尾不能是 `/` |
| `assets[].remarks` | 否 | 字符串，可为空串（缺省 `""`）；不能包含控制字符或换行 |

补充：

- 顶层只允许 `$comment` / `schema` / `version` / `assets`，条目内只允许 `assetId` / `name` / `remarks`；未知字段一律报错。
- 编号由 Golden 导入时分配：`现有最大 assetId + 1`，不重复、不复用已移除的编号（取当前最大值）。
- 资源文件本体位于 `Asset/<name>`（即 `CXXCSS/Asset/` 下的相对路径）。
- 资源的运行期根目录来自 `InkingConfig::AssetPath()`（相对 exe 目录，默认 `Asset`），与 `projectAssetPath` 无关。

## 2. 生成物骨架

以仓库样例（一项资源）为例，生成文件固定长这样：

```cpp
//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp
#include <asset/InkingAssetManager.h>

#include <vector>

void InkingAssetManager::RegisterAllAssets() {
    //每项 {资源编号, 资源名称, 资源备注}
    const std::vector<InkingAssetEntry> entries = {
        {1, "Icon/inking-logo.png", "示例图标（Golden 默认提供）"},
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
- 按 `assets` 数组顺序逐条生成 `{assetId, "name", "remarks"},`；
- `assetId` 写十进制整数（无后缀）；`name` / `remarks` 以 C++ 普通字符串字面量生成，`\`、`"`、`\n`、`\r`、`\t` 转义；
- 空库生成 `const std::vector<InkingAssetEntry> entries = {\n    };`，仍可编译；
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
4. 列表里每条的备注可直接编辑；「移除」只从 JSON 移出登记，不删除 `Asset/` 里的文件；
5. 点资源行的「查看」按 `name` 读取 `Asset/<name>` 做预览：
   - 图片扩展名（`png/jpg/jpeg/gif/webp/bmp/svg/ico/avif`）用 `URL.createObjectURL(file)` 显示缩略图，并显示文件大小与像素尺寸；
   - 非图片显示文件大小/类型、说明文字与下载链接（`download` 为文件名）；
   - 文件不存在（`NotFoundError` 或 fallback 中找不到）提示「找不到资源文件：Asset/<name>」；
   - 只读（fallback）模式从已选文件集合中读取同名 `Asset/...` 文件，同样可预览；
   - 「关闭」、切换视图或移除当前条目时释放 object URL；
6. 只读模式下不可导入（导入按钮禁用），但仍可查看与（导出时）导出 `AssetLibrary.json`。

## 6. 生成前校验清单

`asset-generator.js` 会逐项拒绝（与 `project.js` 的文档校验各自独立复核）：

- `assets` 不是数组；
- 条目不是对象；
- `assetId` 非 1–4294967295 整数，或与前面条目重复；
- `name` 为空、含控制字符、以 `/` 或盘符开头、以 `/` 结尾、含空段、含 `.`/`..` 段，或与前面条目重名（归一化后比较）；
- `remarks` 不是字符串或含控制字符/换行。

所有错误以 `assets[i].<field>` 路径返回；`app.js` 映射为行内错误 `asset:<key>`。

## 7. 验证方式

1. Node 语法与生成检查：

   ```bash
   cd Golden/ProtoWeb
   node --check asset-generator.js
   node --check project.js
   node --check app.js
   node -e '
   const fs=require("fs"), P=require("./project.js"), A=require("./asset-generator.js");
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
