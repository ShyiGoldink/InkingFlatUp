#pragma once

#include <dataStruct/InkingAnchorData.h>
#include <dataStruct/InkingImageFit.h>
#include <dataStruct/InkingLayout.h>

#include <cstdint>

// 矩形视频组件数据：assetId 是全链路唯一的资源口（内部经 InkingAssetManager 读字节）
struct InkingVideoData : InkingAnchorData {
    // 视频资源编号（0 = 无视频，画兜底色）；须为资产表注册的独立文件资源、非图集子图
    std::uint32_t assetId = 0;
    // 视频在组件矩形里的适配模式
    InkingImageFit fit = InkingImageFit::Contain;
    // 打开后自动播放
    bool autoplay = true;
    // 播到结尾自动循环
    bool loop = false;
    // 静音（只影响声音，不影响主时钟）
    bool muted = false;
    // 音量（0..1）
    float volume = 1.0f;
    InkingLayoutItemMode layoutItemMode = InkingLayoutItemMode::Unchanged;
};
