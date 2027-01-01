#pragma once

//InkingFlatUp使用0xAARRGGBB来表示颜色

#include <algorithm>
#include <cstdint>

//颜色通道
struct InkingRgba8 {
    std::uint8_t r = 0;
    std::uint8_t g = 0;
    std::uint8_t b = 0;
    std::uint8_t a = 255;
};

//打包成 0xAARRGGBB。
inline constexpr std::uint32_t InkingMakeColor(std::uint8_t r, std::uint8_t g,
                                         std::uint8_t b, std::uint8_t a) {
    return (static_cast<std::uint32_t>(a) << 24)
         | (static_cast<std::uint32_t>(r) << 16)
         | (static_cast<std::uint32_t>(g) << 8)
         | static_cast<std::uint32_t>(b);
}

//0xAARRGGBB 的四个通道分别指向的内容
inline constexpr std::uint8_t InkingColorAlpha(std::uint32_t color) {
    return static_cast<std::uint8_t>((color >> 24) & 0xFFu);
}
inline constexpr std::uint8_t InkingColorRed(std::uint32_t color) {
    return static_cast<std::uint8_t>((color >> 16) & 0xFFu);
}
inline constexpr std::uint8_t InkingColorGreen(std::uint32_t color) {
    return static_cast<std::uint8_t>((color >> 8) & 0xFFu);
}
inline constexpr std::uint8_t InkingColorBlue(std::uint32_t color) {
    return static_cast<std::uint8_t>(color & 0xFFu);
}

//两个颜色逐通道进行线性插值
inline std::uint32_t InkingMixColor(std::uint32_t from, std::uint32_t to, float t) {
    const float k = std::clamp(t, 0.0f, 1.0f);
    const auto mix = [k](std::uint8_t a, std::uint8_t b) -> std::uint8_t {
        // 结果一定落在 [a,b] 里，+0.5 是四舍五入，不会溢出。
        return static_cast<std::uint8_t>(
            static_cast<float>(a)
            + (static_cast<float>(b) - static_cast<float>(a)) * k + 0.5f);
    };
    return InkingMakeColor(mix(InkingColorRed(from), InkingColorRed(to)),
                     mix(InkingColorGreen(from), InkingColorGreen(to)),
                     mix(InkingColorBlue(from), InkingColorBlue(to)),
                     mix(InkingColorAlpha(from), InkingColorAlpha(to)));
}

