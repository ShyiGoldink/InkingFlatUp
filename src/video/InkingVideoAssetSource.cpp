#include "InkingVideoAssetSource.h"

#include <asset/InkingAssetManager.h>

bool IsPlayableVideoAsset(std::uint32_t id) {
    if (id == 0u) {
        return false;
    }
    InkingAssetEntry entry;
    if (!InkingAssetManager::Instance().GetAssetEntry(id, entry)) {
        return false;
    }
    return entry.atlasAssetId == 0u && !entry.name.empty();
}

bool ReadVideoAssetBytes(std::uint32_t id, std::vector<std::uint8_t>& out,
                         std::string& err) {
    if (id == 0u) {
        err = "assetId 为 0";
        return false;
    }
    InkingAssetEntry entry;
    if (!InkingAssetManager::Instance().GetAssetEntry(id, entry)) {
        err = "视频资产未注册 asset#" + std::to_string(id);
        return false;
    }
    if (entry.atlasAssetId != 0u) {
        err = "图集子图不能作为独立视频资源 asset#" + std::to_string(id);
        return false;
    }
    if (entry.name.empty()) {
        err = "视频资产条目缺文件名 asset#" + std::to_string(id);
        return false;
    }
    out = InkingAssetManager::Instance().ReadAssetData(id);
    if (out.empty()) {
        err = "视频资产读取失败或空文件 asset#" + std::to_string(id);
        return false;
    }
    return true;
}
