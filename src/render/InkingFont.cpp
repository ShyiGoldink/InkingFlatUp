#include <render/InkingFont.h>

#include <asset/InkingAssetManager.h>

#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingFont] WARN %s\n", message.c_str());
}

// 字体句柄必须和它的 IO 流一起活着：SDL_ttf 栅格化期间还会从流读字形数据
struct FontCacheEntry {
    TTF_Font* font = nullptr;
    SDL_IOStream* stream = nullptr;
    // 字节缓冲由同一资产的各字号共享，持有到字体与流都关闭之后
    std::shared_ptr<const std::vector<std::uint8_t>> data;
};

struct FontState {
    // 键 = 资产 id + 字号
    std::unordered_map<std::string, FontCacheEntry> fonts;
    // 按 fontAssetId 共享的字体文件字节，避免每个字号各复制一份
    std::unordered_map<std::uint32_t,
                       std::shared_ptr<const std::vector<std::uint8_t>>> fontData;
    // 兜底 WARN 按请求 id 只报一次
    std::unordered_set<std::uint32_t> fallbackWarnedIds;
    bool ttfInitialized = false;
    bool ttfFailureReported = false;
};

FontState& fontState() {
    static FontState instance;
    return instance;
}

bool EnsureTtf() {
    FontState& state = fontState();
    if (state.ttfInitialized) {
        return true;
    }
    if (!TTF_Init()) {
        return false;
    }
    state.ttfInitialized = true;
    return true;
}

}  // namespace

namespace inking_detail {

std::string FontSizeKey(float pixelSize) {
    return std::to_string(
        static_cast<long long>(std::lround(pixelSize * 100.0f)));
}

TTF_Font* AcquireFont(std::uint32_t fontAssetId, float pixelSize) {
    if (fontAssetId == 0) {
        fontAssetId = kInkingDefaultFontAssetId;
    }
    if (pixelSize <= 0.0f) {
        return nullptr;
    }
    if (!EnsureTtf()) {
        FontState& state = fontState();
        if (!state.ttfFailureReported) {
            state.ttfFailureReported = true;
            LogWarn(std::string("TTF_Init 失败，文字将退化为占位方块：")
                    + SDL_GetError());
        }
        return nullptr;
    }

    FontState& state = fontState();
    const std::string key =
        std::to_string(fontAssetId) + "|" + FontSizeKey(pixelSize);
    const auto found = state.fonts.find(key);
    if (found != state.fonts.end()) {
        return found->second.font;
    }

    std::shared_ptr<const std::vector<std::uint8_t>> bytes;
    const auto dataFound = state.fontData.find(fontAssetId);
    if (dataFound != state.fontData.end()) {
        bytes = dataFound->second;
    } else {
        auto loaded = std::make_shared<std::vector<std::uint8_t>>(
            InkingAssetManager::Instance().ReadAssetData(fontAssetId));
        if (!loaded->empty()) {
            bytes = loaded;
        }
        // 失败也缓存空项：免得每次绘制都去重读文件
        state.fontData.emplace(fontAssetId, bytes);
    }
    if (!bytes || bytes->empty()
        || bytes->size()
               > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
        state.fonts.emplace(key, FontCacheEntry{});
        return nullptr;
    }
    SDL_IOStream* stream = SDL_IOFromConstMem(
        bytes->data(), static_cast<int>(bytes->size()));
    if (stream == nullptr) {
        LogWarn("字体内存流创建失败，文字将退化为占位方块：fontAssetId="
                + std::to_string(fontAssetId) + "，SDL 说：" + SDL_GetError());
        state.fonts.emplace(key, FontCacheEntry{});
        return nullptr;
    }
    TTF_Font* font = TTF_OpenFontIO(stream, false, pixelSize);
    if (font == nullptr) {
        char sizeText[32] = {};
        std::snprintf(sizeText, sizeof(sizeText), "%.1f",
                      static_cast<double>(pixelSize));
        LogWarn("字体打不开，文字将退化为占位方块：fontAssetId="
                + std::to_string(fontAssetId) + "，像素字号=" + sizeText
                + "，SDL 说：" + SDL_GetError());
        SDL_CloseIO(stream);
        // 失败也记一格：免得每次绘制都去试开一次
        state.fonts.emplace(key, FontCacheEntry{});
        return nullptr;
    }
    state.fonts.emplace(key, FontCacheEntry{font, stream, bytes});
    if (fontAssetId == kInkingDefaultFontAssetId) {
        if (!TTF_FontHasGlyph(font, 0x4E2Du)
            || !TTF_FontHasGlyph(font, U'A')) {
            LogWarn("默认字体缺少基本中/英文字形，字体文件可能已被替换");
        }
    }
    return font;
}

std::uint32_t ResolveUsableFontAssetId(std::uint32_t requestedId,
                                       float pixelSize) {
    if (requestedId == 0) {
        requestedId = kInkingDefaultFontAssetId;
    }
    if (AcquireFont(requestedId, pixelSize) != nullptr) {
        return requestedId;
    }
    if (requestedId != kInkingDefaultFontAssetId
        && AcquireFont(kInkingDefaultFontAssetId, pixelSize) != nullptr) {
        FontState& state = fontState();
        if (state.fallbackWarnedIds.insert(requestedId).second) {
            LogWarn("请求字体 id=" + std::to_string(requestedId)
                    + " 打不开，回退到默认字体 id="
                    + std::to_string(kInkingDefaultFontAssetId));
        }
        return kInkingDefaultFontAssetId;
    }
    return 0;
}

void ReleaseFontCache() noexcept {
    FontState& state = fontState();
    for (auto& item : state.fonts) {
        FontCacheEntry& entry = item.second;
        // 先关字体再关流：TTF_CloseFont 之前 SDL_ttf 还可能从流读数据
        if (entry.font != nullptr) {
            TTF_CloseFont(entry.font);
        }
        if (entry.stream != nullptr) {
            SDL_CloseIO(entry.stream);
        }
    }
    state.fonts.clear();
    state.fontData.clear();
    state.fallbackWarnedIds.clear();
    if (state.ttfInitialized) {
        TTF_Quit();
        state.ttfInitialized = false;
    }
}

}  // namespace inking_detail
