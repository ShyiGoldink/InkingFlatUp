#pragma once

// 文字层：把一段文字变成一张纹理并缓存起来，另带一条逐字形的字形图集加速路径
//
// 逐字形路取不到字形（没字体 / 图集满）时一律退回整段纹理
// 字体不在这里：句柄缓存在 InkingFont，纹理表在 InkingTextureCache
// 颜色不进缓存键：纹理烘成白字，画的时候用颜色调制上色

#include <dataStruct/InkingTextRequest.h>
#include <dataStruct/InkingTransform.h>

#include <SDL3/SDL.h>

#include <cstdint>
#include <string_view>

// 量一段文字在给定字号下占多大，设计坐标；拿不到字体时按字号给估算值（宽 = 字号 × 码点数）
InkingTextMetrics InkingMeasureText(const InkingTextRequest& request);

namespace inking_detail {

// 图集里一个字形：落点（设备像素）与前进量
struct GlyphBitmap {
    bool valid = false;  // false = 这次没取到（没字体 / 图集满了）
    int atlasX = 0;
    int atlasY = 0;
    int width = 0;
    int height = 0;
    float advance = 0.0f;  // 设备像素，设计坐标要自己除倍率
};

// 字形图集的观测值
struct GlyphAtlasStats {
    int rasterized = 0;  // 真正栅格化了几次
    int reused = 0;      // 命中缓存几次
    int uploaded = 0;    // 贴进图集几次
    int failed = 0;      // 取不到几次（调用方退回整段渲染）
    int slots = 0;       // 图集里已有多少格
    bool full = false;   // 图集已满：逐字路已短路，只退回整段
};

// 取一个字形：已栅格化过就复用，否则栅格化并贴进图集
// fontAssetId 必须是已解析的有效非 0 字体资产 id（回退只在文字入口做一次）
GlyphBitmap AcquireGlyph(SDL_Renderer* renderer, std::uint32_t fontAssetId,
                         float deviceSize, std::string_view glyph);

GlyphAtlasStats GlyphAtlasSnapshot();

// 图集纹理的句柄（观测用，不要拿去改内容）
SDL_Texture* GlyphAtlasTexture();

// 开关：走不走逐字形那条路（默认走）；关掉 = 回到一段文字一张纹理，供对账用
void SetGlyphAtlasEnabled(bool enabled);
bool IsGlyphAtlasEnabled();

// 丢掉图集与字形表（换烘字比例 / 换渲染器 / 释放时都经过它）
void ReleaseGlyphAtlas();

// 画一段文字，这是文字唯一的绘制入口
// 颜色走纹理调制；width/height 是组件设计尺寸，变换绕组件中心
void PaintText(SDL_Renderer* renderer, const InkingTextRequest& request,
               int width, int height, float magnification, float pixelX,
               float pixelY, const InkingTransformSpec& transform);

// 文字层观测值
struct TextStats {
    std::uint64_t rasterCapped = 0;  // 烘字比例被上限夹住的次数
};

TextStats TextStatsSnapshot() noexcept;

// 烘字比例上限（默认 3，夹在 [1, 8]）；每次调用都会重新武装"触顶告警"
bool SetTextRasterCap(float cap) noexcept;
float GetTextRasterCap() noexcept;

// 销毁渲染器之前必须调：图集 + 纹理缓存 + 字体一起释放，幂等
void ReleaseText() noexcept;

}  // namespace inking_detail
