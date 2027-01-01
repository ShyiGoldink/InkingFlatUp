#include <render/InkingTextureCache.h>

#include <render/InkingBatch.h>

#include <algorithm>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

struct TextureCacheState {
    SDL_Renderer* renderer = nullptr;  // 表里的纹理属于它
    std::unordered_map<std::string, inking_detail::TextureEntry> textures;

    std::uint64_t textureBytes = 0;
    std::uint64_t textureBytesPeak = 0;
    std::uint64_t reservedBytes = 0;  // 外部共享纹理撑住的部分，不可淘汰

    std::uint64_t frameSerial = 0;
    // 纹理表字节预算（含图片与整段文字纹理；不含字形图集，图集由 reservedBytes 保护）
    std::uint64_t budgetBytes = 0;

    std::uint64_t texturesCreated = 0;
    std::uint64_t cacheHits = 0;
    std::uint64_t textureEvictions = 0;

    SDL_ScaleMode imageScaleMode = SDL_SCALEMODE_LINEAR;
};

TextureCacheState& cacheState() {
    static TextureCacheState instance;
    return instance;
}

// 一张 surface 建成纹理后按 RGBA8 算的上界字节数
std::uint64_t TextureBytesOf(const SDL_Surface* surface) {
    if (surface == nullptr || surface->w <= 0 || surface->h <= 0) {
        return 0;
    }
    return static_cast<std::uint64_t>(surface->w)
         * static_cast<std::uint64_t>(surface->h) * 4u;
}

// 记账必须在拿到有效句柄之后：先记后建会留下永不释放的一笔
void NoteTextureBytesAdded(std::uint64_t bytes) {
    TextureCacheState& state = cacheState();
    state.textureBytes += bytes;
    if (state.textureBytes > state.textureBytesPeak) {
        state.textureBytesPeak = state.textureBytes;
    }
}

// 钳到 0：顺序错一次时宁可变小，也不能下溢成天文数字
void NoteTextureBytesRemoved(std::uint64_t bytes) {
    TextureCacheState& state = cacheState();
    state.textureBytes =
        bytes <= state.textureBytes ? state.textureBytes - bytes : 0;
}

// 缓存契约：全局文字/图集缓存同一时刻只属于一台渲染器；切渲染器或销毁渲染器之前，
// 调用方必须先调 inking_detail::ReleaseText()。
// 正常路径下下面“渲染器换人”的分支不应被触发（指针相同会直接返回）；一旦走到，
// 说明调用方漏了契约——旧句柄可能已随已销毁的旧渲染器一起失效，所以这里只清表
// 销账、绝不 SDL_DestroyTexture（对死句柄 Destroy 就是野指针操作）。
void EnsureRenderer(SDL_Renderer* renderer) {
    TextureCacheState& state = cacheState();
    if (state.renderer == renderer) {
        return;
    }
    for (const auto& item : state.textures) {
        NoteTextureBytesRemoved(item.second.bytes);
    }
    state.textures.clear();
    state.renderer = renderer;
}

}  // namespace

namespace inking_detail {

TextureCacheStats TextureCacheStatsSnapshot() noexcept {
    const TextureCacheState& state = cacheState();
    TextureCacheStats stats;
    stats.texturesCreated = state.texturesCreated;
    stats.cacheHits = state.cacheHits;
    stats.textureBytes = state.textureBytes;
    stats.textureBytesPeak = state.textureBytesPeak;
    stats.textureCount = state.textures.size();
    stats.textureEvictions = state.textureEvictions;
    return stats;
}

TextureEntry* FindTexture(SDL_Renderer* renderer, const std::string& key) {
    if (renderer == nullptr) {
        return nullptr;
    }
    EnsureRenderer(renderer);
    TextureCacheState& state = cacheState();
    const auto found = state.textures.find(key);
    if (found == state.textures.end()) {
        return nullptr;
    }
    ++state.cacheHits;
    // 命中就是本帧用过：LRU 全靠这一行
    found->second.lastUsedFrame = state.frameSerial;
    return &found->second;
}

TextureEntry* InsertTexture(SDL_Renderer* renderer, const std::string& key,
                            SDL_Surface* surface, bool isImage) {
    if (renderer == nullptr || surface == nullptr) {
        return nullptr;
    }
    SDL_Texture* texture = SDL_CreateTextureFromSurface(renderer, surface);
    if (texture == nullptr) {
        return nullptr;
    }
    EnsureRenderer(renderer);
    TextureCacheState& state = cacheState();

    // 键已存在（不该发生，调用方总是先 Find）：保留已有项，新纹理丢掉
    const auto existing = state.textures.find(key);
    if (existing != state.textures.end()) {
        SDL_DestroyTexture(texture);
        return &existing->second;
    }

    TextureEntry entry;
    entry.texture = texture;
    entry.width = static_cast<float>(surface->w);
    entry.height = static_cast<float>(surface->h);
    entry.isImage = isImage;
    entry.bytes = TextureBytesOf(surface);
    // 刚建出来的纹理当然本帧用过：淘汰只丢更老的，不能丢正在画的这张
    entry.lastUsedFrame = state.frameSerial;
    SDL_SetTextureBlendMode(entry.texture, SDL_BLENDMODE_BLEND);
    // 入表之前把采样模式设完，读者不必担心表里有张没设模式的纹理
    SDL_SetTextureScaleMode(
        entry.texture,
        isImage ? state.imageScaleMode : SDL_SCALEMODE_LINEAR);

    ++state.texturesCreated;
    NoteTextureBytesAdded(entry.bytes);
    auto inserted = state.textures.emplace(key, entry);
    return &inserted.first->second;
}

void SetScaleModeForImageEntries(SDL_ScaleMode mode) noexcept {
    TextureCacheState& state = cacheState();
    state.imageScaleMode = mode;
    for (auto& pair : state.textures) {
        TextureEntry& entry = pair.second;
        // 只碰图片：字形纹理跟着改会变成带锯齿的字
        if (!entry.isImage || entry.texture == nullptr) {
            continue;
        }
        SDL_SetTextureScaleMode(entry.texture, mode);
    }
}

void AddExternalTextureBytes(std::uint64_t bytes) noexcept {
    NoteTextureBytesAdded(bytes);
}

void RemoveExternalTextureBytes(std::uint64_t bytes) noexcept {
    NoteTextureBytesRemoved(bytes);
}

void SetReservedTextureBytes(std::uint64_t bytes) noexcept {
    cacheState().reservedBytes = bytes;
}

// 纹理表字节预算（含图片与整段文字纹理；不含字形图集，图集由 reservedBytes 保护）；
// 0（默认）= 不淘汰
void SetTextureBudget(std::uint64_t bytes) noexcept {
    cacheState().budgetBytes = bytes;
}

std::uint64_t GetTextureBudget() noexcept { return cacheState().budgetBytes; }

// 帧首：推进帧号，超预算时按 LRU 淘汰；由 InkingScene::Render 在 BeginFrame 之后
// 自动调用（超预算时会调 FlushGeometry，必须在批帧打开后）
void BeginTextureFrame(SDL_Renderer* renderer) noexcept {
    if (renderer == nullptr) {
        return;  // 没有渲染器就没有纹理，帧号也不必推进
    }
    TextureCacheState& state = cacheState();
    ++state.frameSerial;

    const std::uint64_t budget = state.budgetBytes;
    if (budget == 0 || state.textureBytes <= budget) {
        return;  // 默认档：一个字节都不动
    }
    if (budget <= state.reservedBytes) {
        return;  // 预算比共享图集还小：淘汰救不了场
    }

    // 批里可能还引用着等一下要丢的纹理：先刷出去，顺序不能反
    FlushGeometry();

    // 候选 = 本帧没碰过的条目；同帧的按键名排，保证淘汰顺序确定
    std::vector<std::pair<std::uint64_t, const std::string*>> victims;
    victims.reserve(state.textures.size());
    for (const auto& item : state.textures) {
        if (item.second.lastUsedFrame < state.frameSerial) {
            victims.emplace_back(item.second.lastUsedFrame, &item.first);
        }
    }
    std::sort(victims.begin(), victims.end(),
              [](const std::pair<std::uint64_t, const std::string*>& a,
                 const std::pair<std::uint64_t, const std::string*>& b) {
                  if (a.first != b.first) {
                      return a.first < b.first;
                  }
                  return *a.second < *b.second;
              });

    for (const auto& victim : victims) {
        if (state.textureBytes <= budget) {
            break;
        }
        const auto it = state.textures.find(*victim.second);
        if (it == state.textures.end()) {
            continue;
        }
        if (it->second.texture != nullptr) {
            SDL_DestroyTexture(it->second.texture);
        }
        NoteTextureBytesRemoved(it->second.bytes);
        state.textures.erase(it);
        ++state.textureEvictions;
    }
}

void ReleaseTextureCache() noexcept {
    TextureCacheState& state = cacheState();
    for (auto& item : state.textures) {
        if (item.second.texture != nullptr) {
            SDL_DestroyTexture(item.second.texture);
        }
        NoteTextureBytesRemoved(item.second.bytes);
    }
    state.textures.clear();
    state.renderer = nullptr;
}

}  // namespace inking_detail
