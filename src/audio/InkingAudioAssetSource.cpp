#include "InkingAudioState.h"

#include <asset/InkingAssetManager.h>

bool ReadAudioAsset(std::uint32_t assetId, std::vector<std::uint8_t>& outBytes,
                    std::string& outDisplayName, std::string& outError) {
    if (assetId == 0u) {
        outError = "assetId 为 0";
        return false;
    }
    InkingAssetEntry entry;
    if (!InkingAssetManager::Instance().GetAssetEntry(assetId, entry)) {
        outError = "资产未注册 asset#" + std::to_string(assetId);
        return false;
    }
    if (entry.atlasAssetId != 0u) {
        outError = "图集子图不能作为独立音频资源 asset#" + std::to_string(assetId);
        return false;
    }
    if (entry.name.empty()) {
        outError = "资产条目缺文件名 asset#" + std::to_string(assetId);
        return false;
    }
    outBytes = InkingAssetManager::Instance().ReadAssetData(assetId);
    if (outBytes.empty()) {
        outError = "资产读取失败或空文件 asset#" + std::to_string(assetId);
        return false;
    }
    outDisplayName = entry.name;
    return true;
}
