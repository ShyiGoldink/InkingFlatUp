#pragma once

#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>
#include <image/InkingImageData.h>

#include <cstdint>
#include <string>

// 单个状态的样式：color 为 0 表示沿用按钮底色，width/height <= 0 表示沿用组件自身尺寸
struct InkingButtonStateStyle {
    std::uint32_t color = 0;
    InkingTransformSpec transform{};
    float width = 0.0f;
    float height = 0.0f;
};

// 三态样式配置；transitionSeconds <= 0 表示状态切换立即到位
struct InkingButtonThreeState {
    InkingButtonStateStyle normal{};
    InkingButtonStateStyle hover{};
    InkingButtonStateStyle pressed{};
    float transitionSeconds = 0.0f;
};

// 按钮数据：图片数据之上加文字、形状与三态样式
struct InkingButtonData : InkingImageData {
    std::string text;
    float fontSize = 16.0f;
    std::uint32_t fontAssetId = 0;
    std::uint32_t textColor = 0xFFFFFFFFu;
    InkingButtonThreeState threeState{};
    InkingShapeSpec shape = InkingShapeSpec::Rect();
};
