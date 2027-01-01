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
