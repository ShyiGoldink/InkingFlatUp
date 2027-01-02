#pragma once

#include <dataStruct/InkingShapeSpec.h>
#include <image/InkingImageData.h>

#include <cstdint>
#include <string>

// 按钮数据：图片数据之上加文字、形状与颜色
// color / textColor 为 0 表示跟随当前主题的三态默认色（InkingConfig），非 0 固定此色：
//   底色   Normal = SurfaceLow  Hover = SurfaceHigh  Pressed = Accent
//   文字色 Normal = TextPrimary Hover = TextPrimary Pressed = TextOnAccent
struct InkingButtonData : InkingImageData {
    InkingButtonData() noexcept {
        // 父结构 InkingAnchorData::color 的默认是通用占位蓝；按钮底色默认 0（跟随主题三态色）
        color = 0;
    }

    std::string text;
    float fontSize = 16.0f;
    std::uint32_t fontAssetId = 0;
    // 0 = 跟随主题三态文字色，非 0 固定
    std::uint32_t textColor = 0;
    InkingShapeSpec shape = InkingShapeSpec::Rect();
};
