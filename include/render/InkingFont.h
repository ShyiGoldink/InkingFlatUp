#pragma once

// 字体层：TTF 初始化、按 fontAssetId 经 InkingAssetManager 开字体并缓存句柄与流、默认字体兜底
//
// 字体与渲染器无关，可以跨渲染器活着；只有 ReleaseFontCache 才会关掉
// 与纹理缓存的唯一联系是字体句柄属于文字层自己，不进行图形资产层

#include <dataStruct/InkingTextRequest.h>

#include <SDL3_ttf/SDL_ttf.h>

#include <cstdint>
#include <string>

namespace inking_detail {

// 字号到缓存键：按百分之一取整，避开浮点键的精度抖动
std::string FontSizeKey(float pixelSize);

// 把请求字体 id 解析成当前能打开的 id：0 归一为默认字体；打不开时回退默认字体；
// 连默认字体也打不开返回 0
std::uint32_t ResolveUsableFontAssetId(std::uint32_t requestedId, float pixelSize);

// 取字体句柄（按 资产 id + 字号 缓存；失败也缓存一格空，免得每帧重试）
TTF_Font* AcquireFont(std::uint32_t fontAssetId, float pixelSize);

// 关掉全部字体、流并 TTF_Quit；幂等
void ReleaseFontCache() noexcept;

}  // namespace inking_detail
