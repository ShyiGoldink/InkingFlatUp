#pragma once

// 文字请求与度量：文字层唯一的数据面，不含 SDL 类型，公开头可以引

#include <cstdint>
#include <string>

// 一次文字请求，也是文字纹理缓存键的来源
struct InkingTextRequest {
    std::string text;        // 要画的文字，UTF-8
    float fontSize = 16.0f;  // 设计坐标字号（SDL3_ttf 的 DPI 是 72，点数即像素）
    // 字体资源 id；0 = 使用默认字体 kInkingDefaultFontAssetId（霞鹜文楷 Lite）
    std::uint32_t fontAssetId = 0;

    std::uint32_t color = 0xFFFFFFFFu;  // 文字色 0xAARRGGBB

    // 文字块左上角在组件本地的偏移（设计坐标）；只影响绘制，不影响测量
    float offsetX = 0.0f;
    float offsetY = 0.0f;

    bool Empty() const noexcept { return text.empty(); }
};

// 量出来的文字尺寸，设计坐标
struct InkingTextMetrics {
    float width = 0.0f;
    float height = 0.0f;
};
