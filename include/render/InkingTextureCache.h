#pragma once

// 通用纹理缓存层：一张表装所有纹理（文字整段 / 图片），带字节账本与 LRU 淘汰
//
// 键由调用方拼，本层不认识任何前缀；表在谁手里谁负责查与建
// 纹理属于渲染器：销毁渲染器之前必须调 ReleaseTextureCache

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>

namespace inking_detail {

// 纹理表的一项
struct TextureEntry {
    SDL_Texture* texture = nullptr;
    float width = 0.0f;   // 设备像素
    float height = 0.0f;
    bool isImage = false;  // 只决定采样模式：图片跟采样开关，文字恒 LINEAR
    // 显存占用上界：宽 × 高 × 4（RGBA8）。拿不到真实像素格式，偏高是安全方向
    std::uint64_t bytes = 0;
    // 最后一次被用到是第几帧（帧号由 BeginTextureFrame 递增），淘汰只按它排序
    std::uint64_t lastUsedFrame = 0;
};

// 缓存观测值
struct TextureCacheStats {
    std::uint64_t texturesCreated = 0;
    std::uint64_t cacheHits = 0;
    // 纹理表 + 外部共享纹理（字形图集）的字节上界
    std::uint64_t textureBytes = 0;
    std::uint64_t textureBytesPeak = 0;  // 只增不减
    std::uint64_t textureCount = 0;      // 当场数纹理表，不含外部共享纹理
    std::uint64_t textureEvictions = 0;
};

TextureCacheStats TextureCacheStatsSnapshot() noexcept;

// 查表：命中刷 lastUsedFrame 并计一次命中；没有返回 nullptr
TextureEntry* FindTexture(SDL_Renderer* renderer, const std::string& key);

// 把一张 surface 建成纹理并放进表里；键已存在时返回已有项（新纹理丢弃）
TextureEntry* InsertTexture(SDL_Renderer* renderer, const std::string& key,
                            SDL_Surface* surface, bool isImage);

// 图片采样模式切换：只重设表里标了 isImage 的纹理，字形纹理恒 LINEAR
void SetScaleModeForImageEntries(SDL_ScaleMode mode) noexcept;

// 外部共享纹理（字形图集）的字节记账：它的字节进账本，但不进纹理表
void AddExternalTextureBytes(std::uint64_t bytes) noexcept;
void RemoveExternalTextureBytes(std::uint64_t bytes) noexcept;
// 不可淘汰的保留字节（图集）：预算不比它大时放弃淘汰，否则每帧清表重烘更糟
void SetReservedTextureBytes(std::uint64_t bytes) noexcept;

// 纹理表字节预算（含图片与整段文字纹理；不含字形图集，图集由 reservedBytes 保护），
// 0（默认）= 不淘汰
void SetTextureBudget(std::uint64_t bytes) noexcept;
std::uint64_t GetTextureBudget() noexcept;

// 帧首：推进帧号，超预算时按 LRU 淘汰；由 InkingScene::Render 在 BeginFrame 之后
// 自动调用（超预算时会调 FlushGeometry，必须在批帧打开后）
void BeginTextureFrame(SDL_Renderer* renderer) noexcept;

// 放掉全部纹理并销账；幂等；渲染器销毁之前必须调
void ReleaseTextureCache() noexcept;

}  // namespace inking_detail
