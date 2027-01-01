//此为Golden生成，如果不想依赖Golden生成，请移步至src/asset/MyAssetLibrary.cpp
#include <asset/InkingAssetManager.h>

#include <vector>

void InkingAssetManager::RegisterAllAssets() {
    //每项 {资源编号, 资源名称, 资源备注[, 图集资源编号, 图集X, 图集Y, 图集W, 图集H]}
    const std::vector<InkingAssetEntry> entries = {
        {1, "Icon/inking-logo.png", "示例图标（Golden 默认提供）"},
        {2, "Font/LXGWWenKaiLite-Regular.ttf", "项目默认字体（LXGW WenKai Lite）"},
    };
    for (const InkingAssetEntry& entry : entries) {
        RegisterAsset(entry);
    }
    RegisterMyAssets();
}
