#pragma once

#include <dataStruct/InkingTextData.h>

#include <cstdint>
#include <string>

using InkingTextKeyId = std::uint32_t;
inline constexpr InkingTextKeyId kInvalidInkingTextKeyId = 0xFFFFFFFFu;

struct InkingLanguageSpec {
    std::string language;
    std::uint32_t fontAssetId = 0;
    std::uint32_t jsonAssetId = 0;
};

struct InkingTextsData : InkingAnchorData {
    std::string key;
    float fontSize = 16.0f;
    std::uint32_t textColor = 0xFF1C1C1Cu;
    InkingTextAlignH alignH = InkingTextAlignH::Center;
    InkingTextAlignV alignV = InkingTextAlignV::Middle;
    InkingLayoutItemMode layoutItemMode = InkingLayoutItemMode::Unchanged;
};
