//这里是自己管理的资源，但最好统一为一种资源管理，Golden或者自己手动，避免资源冲突和混淆
#include <asset/InkingAssetManager.h>

#include <vector>

void InkingAssetManager::RegisterMyAssets() {
    //每项 {资源编号, 资源名称, 资源备注}
    const std::vector<InkingAssetEntry> entries = {
    };
    for (const InkingAssetEntry& entry : entries) {
        RegisterAsset(entry);
    }
}
