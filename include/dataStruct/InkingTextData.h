#pragma once

#include <dataStruct/InkingAnchorData.h>
#include <dataStruct/InkingLayout.h>

#include <cstdint>
#include <string>

enum class InkingTextAlignH : std::uint8_t {
    Left = 0,
    Center,
    Right
};

enum class InkingTextAlignV : std::uint8_t {
    Top = 0,
    Middle,
    Bottom
};

struct InkingTextData : InkingAnchorData {
    std::string text;
    float fontSize = 16.0f;
    std::uint32_t fontAssetId = 0;
    std::uint32_t textColor = 0xFF1C1C1Cu;
    InkingTextAlignH alignH = InkingTextAlignH::Center;
    InkingTextAlignV alignV = InkingTextAlignV::Middle;
    InkingLayoutItemMode layoutItemMode = InkingLayoutItemMode::Unchanged;
};

struct InkingTextMeasureCache {
    bool valid = false;
    std::string text;
    float fontSize = 0.0f;
    std::uint32_t fontAssetId = 0;
    float width = 0.0f;
    float height = 0.0f;
};
