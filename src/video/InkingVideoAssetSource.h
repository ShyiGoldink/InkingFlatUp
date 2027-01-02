#pragma once

#include <cstdint>
#include <string>
#include <vector>

// 视频侧资产桥接声明：同名 .cpp 是 src/video 下唯一允许碰资产表（资产管理器）的文件
bool IsPlayableVideoAsset(std::uint32_t id);
bool ReadVideoAssetBytes(std::uint32_t id, std::vector<std::uint8_t>& out,
                         std::string& err);
