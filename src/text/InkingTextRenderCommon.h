#pragma once

#include <dataStruct/InkingTextData.h>
#include <dataStruct/InkingTransform.h>

#include <cstdint>
#include <string>

struct SDL_Renderer;

struct InkingSingleLineDrawParams {
    std::string text;
    float fontSize = 16.0f;
    std::uint32_t fontAssetId = 0;
    std::uint32_t color = 0xFF1C1C1Cu;
    InkingTextAlignH alignH = InkingTextAlignH::Center;
    InkingTextAlignV alignV = InkingTextAlignV::Middle;
    float pixelX = 0.0f;
    float pixelY = 0.0f;
    int width = 0;
    int height = 0;
    InkingTransformSpec transform{};
};

std::string InkingSanitizeSingleLine(std::string text);

void InkingPaintAlignedSingleLine(SDL_Renderer* renderer,
                                  const InkingSingleLineDrawParams& params,
                                  InkingTextMeasureCache& cache);
