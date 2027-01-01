#include <render/InkingGlyphAtlas.h>
#include <render/InkingTextTexture.h>

#include <render/InkingDraw.h>
#include <render/InkingFont.h>
#include <render/InkingTextureCache.h>
#include <render/InkingBatch.h>

#include <InkingConfig.h>

#include <SDL3_ttf/SDL_ttf.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingTextTexture] WARN %s\n", message.c_str());
}

// 烘字比例上限的默认值与取值范围
constexpr float kDefaultTextRasterCap = 3.0f;
constexpr float kMinTextRasterCap = 1.0f;
constexpr float kMaxTextRasterCap = 8.0f;

// 文字层自己的状态：整段纹理不在这里（在纹理缓存层），图集是文字层私有
struct TextState {
    // 上一次烘字用的"1 逻辑单位 = 多少设备像素"，变了就丢图集
    float rasterRatio = 1.0f;
    float rasterCap = kDefaultTextRasterCap;
    std::uint64_t rasterCapped = 0;
    bool rasterCapReported = false;

    bool glyphAtlasEnabled = true;
    SDL_Renderer* atlasRenderer = nullptr;  // 图集纹理属于它
    SDL_Texture* glyphAtlas = nullptr;
    SDL_Surface* glyphAtlasSurface = nullptr;
    InkingGlyphAtlas glyphPacker{1024};
    // 图集已满：逐字路短路到整段，否则每帧把整段文字白烘一遍
    bool glyphAtlasFull = false;
    std::unordered_map<std::string, inking_detail::GlyphBitmap> glyphs;
    inking_detail::GlyphAtlasStats glyphStats{};
    std::uint64_t glyphAtlasBytes = 0;
};

TextState& textState() {
    static TextState instance;
    return instance;
}

// UTF-8 码点数：数非续字节就够
std::size_t CodePointCount(const std::string& text) {
    std::size_t count = 0;
    for (const unsigned char byte : text) {
        if ((byte & 0xC0u) != 0x80u) {
            ++count;
        }
    }
    return count;
}

// 渲染器当前"1 逻辑单位 = 多少设备像素"，拿不到按 1
float RendererDeviceRatio(SDL_Renderer* renderer) {
    if (renderer == nullptr) {
        return 1.0f;
    }
    int logicalWidth = 0;
    int logicalHeight = 0;
    SDL_RendererLogicalPresentation mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (!SDL_GetRenderLogicalPresentation(renderer, &logicalWidth, &logicalHeight,
                                          &mode)
        || logicalWidth <= 0 || logicalHeight <= 0) {
        return 1.0f;
    }
    int outputWidth = 0;
    int outputHeight = 0;
    if (!SDL_GetCurrentRenderOutputSize(renderer, &outputWidth, &outputHeight)
        || outputWidth <= 0 || outputHeight <= 0) {
        return 1.0f;
    }
    const float scaleX =
        static_cast<float>(outputWidth) / static_cast<float>(logicalWidth);
    const float scaleY =
        static_cast<float>(outputHeight) / static_cast<float>(logicalHeight);
    const float ratio = scaleX < scaleY ? scaleX : scaleY;
    return ratio < 1.0f ? 1.0f : ratio;  // 缩小窗口时不降清
}

// 取当前烘字比例，比例变化时丢掉过期的字形图集；触顶时计数并报一次
float currentRasterRatio(SDL_Renderer* renderer) {
    const float raw = RendererDeviceRatio(renderer);
    TextState& state = textState();
    const float cap = state.rasterCap;
    float ratio = raw;
    if (raw > cap) {
        ratio = cap;
        ++state.rasterCapped;
        if (!state.rasterCapReported) {
            state.rasterCapReported = true;
            char detail[256];
            std::snprintf(
                detail, sizeof(detail),
                "文字按 %.2f× 烘，但屏幕要 %.2f×（设计 %d×%d）——超出上限后会被"
                "放大，字会偏糊。要更清就调 inking_detail::SetTextRasterCap(%.1f)",
                static_cast<double>(cap), static_cast<double>(raw),
                InkingConfig::GetDesignWidth(), InkingConfig::GetDesignHeight(),
                static_cast<double>(raw));
            LogWarn(detail);
        }
    }
    if (std::fabs(ratio - state.rasterRatio) > 0.01f) {
        // 只丢图集不丢纹理表：那张表里还有图片纹理，与比例无关
        inking_detail::ReleaseGlyphAtlas();
        state.rasterRatio = ratio;
    }
    return ratio;
}

// 清掉图集与字形表的全部记账；destroyTexture 只在当前渲染器仍活着时传 true。
// 渲染器换人分支只能传 false：旧图集句柄可能已随旧渲染器一起失效。
void DropGlyphAtlas(bool destroyTexture) {
    TextState& state = textState();
    if (state.glyphAtlas != nullptr) {
        if (destroyTexture) {
            SDL_DestroyTexture(state.glyphAtlas);
        }
        state.glyphAtlas = nullptr;
    }
    inking_detail::RemoveExternalTextureBytes(state.glyphAtlasBytes);
    inking_detail::SetReservedTextureBytes(0);
    state.glyphAtlasBytes = 0;
    if (state.glyphAtlasSurface != nullptr) {
        SDL_DestroySurface(state.glyphAtlasSurface);
        state.glyphAtlasSurface = nullptr;
    }
    state.glyphPacker.Reset();
    state.glyphs.clear();
    state.glyphStats = inking_detail::GlyphAtlasStats{};
    // 新图集是空的，满了这个结论作废
    state.glyphAtlasFull = false;
    state.atlasRenderer = nullptr;
}

// 缓存契约：全局文字/图集缓存同一时刻只属于一台渲染器；切渲染器或销毁渲染器之前，
// 调用方必须先调 inking_detail::ReleaseText()。正常路径下“指针不同”分支不应被触发；
// 万一走到说明调用方漏了契约，与 TextureCache::EnsureRenderer 同口径：只清表销账、
// 不 SDL_DestroyTexture（旧图集句柄可能已随旧渲染器失效，Destroy 就是野指针操作）。
void EnsureAtlasRenderer(SDL_Renderer* renderer) {
    TextState& state = textState();
    if (state.atlasRenderer != nullptr && state.atlasRenderer != renderer) {
        DropGlyphAtlas(false);
    }
}

// 取或烘一段文字的整段纹理；键 = 字体资产 id + 设备字号 + 文本，颜色不进键
inking_detail::TextureEntry* AcquireTextTexture(SDL_Renderer* renderer,
                                                const InkingTextRequest& request,
                                                std::uint32_t fontAssetId,
                                                float deviceSize) {
    TTF_Font* font = inking_detail::AcquireFont(fontAssetId, deviceSize);
    if (font == nullptr) {
        return nullptr;
    }
    const std::string key =
        std::to_string(fontAssetId) + "|" + inking_detail::FontSizeKey(deviceSize)
        + "|" + request.text;
    if (inking_detail::TextureEntry* hit =
            inking_detail::FindTexture(renderer, key)) {
        return hit;
    }

    // 白字：颜色留给纹理调制
    const SDL_Color white{255, 255, 255, 255};
    SDL_Surface* surface = TTF_RenderText_Blended(font, request.text.c_str(),
                                                  request.text.size(), white);
    if (surface == nullptr) {
        return nullptr;
    }
    inking_detail::TextureEntry* entry =
        inking_detail::InsertTexture(renderer, key, surface, false);
    SDL_DestroySurface(surface);
    return entry;
}

// 退化画法：一块"字号 × 码点数"的实心方块，不跟变换走
void PaintPlaceholder(SDL_Renderer* renderer, const InkingTextRequest& request,
                      float deviceSize, float pixelX, float pixelY,
                      float magnification) {
    const float width =
        deviceSize * static_cast<float>(CodePointCount(request.text));
    const float height = deviceSize;
    const SDL_FRect rect{pixelX + request.offsetX * magnification,
                         pixelY + request.offsetY * magnification, width,
                         height};
    // 直接绘制绕开几何批：必须先刷批，否则会被后刷的批次盖住
    inking_detail::NoteImmediateDraw();
    inking_detail::setDrawColor(
        renderer,
        InkingColorAlpha(request.color) == 0u ? 0xFFFFFFFFu : request.color);
    SDL_RenderFillRect(renderer, &rect);
}

// 按 \n 切行（\r 丢掉，\r\n 也认）
std::vector<std::string> SplitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::string current;
    for (const char ch : text) {
        if (ch == '\r') {
            continue;
        }
        if (ch == '\n') {
            lines.push_back(current);
            current.clear();
            continue;
        }
        current.push_back(ch);
    }
    lines.push_back(current);
    return lines;
}

// 逐字形画：一行行排、一个个从图集取；取不到任何一个字形就整体退回整段
bool PaintTextGlyphByGlyph(SDL_Renderer* renderer,
                           const InkingTextRequest& request,
                           std::uint32_t fontAssetId, float deviceSize,
                           float rasterScale, float ratio, int width,
                           int height, float mag, float pixelX, float pixelY,
                           const InkingTransformSpec& transform) {
    EnsureAtlasRenderer(renderer);
    TextState& state = textState();
    if (state.glyphAtlasFull) {
        return false;
    }
    TTF_Font* font = inking_detail::AcquireFont(fontAssetId, deviceSize);
    if (font == nullptr) {
        return false;  // 没字体：交给整段那条路（它会走退化画法）
    }

    // 行高取单字符位图的高度（自带基线以上空白），两条路行距来源不同
    int probeWidth = 0;
    int lineHeight = 0;
    if (!TTF_GetStringSize(font, "M", 1, &probeWidth, &lineHeight)
        || lineHeight <= 0) {
        return false;
    }

    const InkingGlyphMeasure measure = [font](std::string_view glyph) {
        int w = 0;
        int h = 0;
        if (!TTF_GetStringSize(font, std::string(glyph).c_str(), glyph.size(),
                               &w, &h)) {
            return 0.0f;
        }
        return static_cast<float>(w);
    };

    const std::vector<std::string> lines = SplitLines(request.text);
    struct Cell {
        inking_detail::GlyphBitmap bitmap;
        float x = 0.0f;
        float y = 0.0f;
    };
    std::vector<Cell> cells;
    cells.reserve(request.text.size());

    // 先把所有字形取齐再开始画：取字形会动图集纹理，必须在画之前做完
    for (std::size_t index = 0; index < lines.size(); ++index) {
        const float lineTop =
            static_cast<float>(index) * static_cast<float>(lineHeight);
        const std::vector<InkingGlyphPlacement> placements =
            InkingLayOutGlyphs(lines[index], 0.0f, measure);
        for (const InkingGlyphPlacement& placement : placements) {
            const inking_detail::GlyphBitmap bitmap = inking_detail::AcquireGlyph(
                renderer, fontAssetId, deviceSize,
                std::string_view(lines[index])
                    .substr(placement.offset, placement.length));
            if (!bitmap.valid) {
                return false;
            }
            cells.push_back(Cell{bitmap, placement.x, lineTop});
        }
    }
    if (cells.empty()) {
        return true;  // 空文本算处理过了
    }

    SDL_Texture* atlas = state.glyphAtlas;
    if (atlas == nullptr) {
        return false;
    }
    SDL_SetTextureColorMod(atlas, InkingColorRed(request.color),
                           InkingColorGreen(request.color),
                           InkingColorBlue(request.color));
    SDL_SetTextureAlphaMod(atlas, InkingColorAlpha(request.color));

    // 纹理绘制是批次边界：先刷几何
    inking_detail::NoteImmediateDraw();

    for (const Cell& cell : cells) {
        const SDL_FRect source{
            static_cast<float>(cell.bitmap.atlasX),
            static_cast<float>(cell.bitmap.atlasY),
            static_cast<float>(cell.bitmap.width),
            static_cast<float>(cell.bitmap.height)};
        // 字形落点是设备像素，进绘制前除回设计坐标口径
        inking_detail::drawTextureTransformed(
            renderer, atlas, request.offsetX + cell.x / rasterScale,
            request.offsetY + cell.y / rasterScale,
            static_cast<float>(cell.bitmap.width) / ratio,
            static_cast<float>(cell.bitmap.height) / ratio, width, height, mag,
            pixelX, pixelY, transform, &source);
    }
    return true;
}

}  // namespace

InkingTextMetrics InkingMeasureText(const InkingTextRequest& request) {
    InkingTextMetrics metrics;
    if (request.Empty() || request.fontSize <= 0.0f) {
        return metrics;
    }
    const std::uint32_t fontId = inking_detail::ResolveUsableFontAssetId(
        request.fontAssetId, request.fontSize);
    if (fontId != 0) {
        if (TTF_Font* font = inking_detail::AcquireFont(fontId, request.fontSize)) {
            int width = 0;
            int height = 0;
            if (TTF_GetStringSize(font, request.text.c_str(), request.text.size(),
                                  &width, &height)) {
                metrics.width = static_cast<float>(width);
                metrics.height = static_cast<float>(height);
                return metrics;
            }
        }
    }
    // 没字体：与退化画法一致的估算
    metrics.width =
        request.fontSize * static_cast<float>(CodePointCount(request.text));
    metrics.height = request.fontSize;
    return metrics;
}

namespace inking_detail {

GlyphBitmap AcquireGlyph(SDL_Renderer* renderer, std::uint32_t fontAssetId,
                         float deviceSize, std::string_view glyph) {
    GlyphBitmap result;
    if (renderer == nullptr || glyph.empty() || deviceSize < 1.0f) {
        return result;
    }
    EnsureAtlasRenderer(renderer);
    TextState& state = textState();
    if (fontAssetId == 0) {
        ++state.glyphStats.failed;
        return result;
    }

    // 键 = 字体资产 id + 字号 + 字形：同一个字在不同字符串里只栅格化一次
    std::string key = std::to_string(fontAssetId);
    key += '|';
    key += FontSizeKey(deviceSize);
    key += '|';
    key.append(glyph);

    const auto found = state.glyphs.find(key);
    if (found != state.glyphs.end()) {
        ++state.glyphStats.reused;
        return found->second;
    }

    TTF_Font* font = AcquireFont(fontAssetId, deviceSize);
    if (font == nullptr) {
        ++state.glyphStats.failed;
        return result;
    }

    const std::string single(glyph);
    int textWidth = 0;
    int textHeight = 0;
    if (!TTF_GetStringSize(font, single.c_str(), single.size(), &textWidth,
                           &textHeight)) {
        ++state.glyphStats.failed;
        return result;
    }
    const SDL_Color white{255, 255, 255, 255};
    SDL_Surface* surface =
        TTF_RenderText_Blended(font, single.c_str(), single.size(), white);
    if (surface == nullptr) {
        ++state.glyphStats.failed;
        return result;
    }
    ++state.glyphStats.rasterized;

    // 图集：CPU 侧 surface + 一张普通纹理，贴格走 blit + 按矩形上传
    if (state.glyphAtlasSurface == nullptr) {
        state.glyphAtlasSurface =
            SDL_CreateSurface(state.glyphPacker.Size(), state.glyphPacker.Size(),
                              SDL_PIXELFORMAT_ARGB8888);
        if (state.glyphAtlasSurface == nullptr) {
            SDL_DestroySurface(surface);
            ++state.glyphStats.failed;
            return result;
        }
        SDL_FillSurfaceRect(state.glyphAtlasSurface, nullptr, 0);
    }

    // 本格尺寸先记下：surface 销毁后还要写日志
    const int glyphWidth = surface->w;
    const int glyphHeight = surface->h;
    const InkingGlyphAtlas::Slot slot =
        state.glyphPacker.Insert(glyphWidth, glyphHeight);
    if (!slot.valid) {
        // 图集满了：不硬塞，退回整段渲染；WARN 只在 false → true 那一次发
        SDL_DestroySurface(surface);
        ++state.glyphStats.failed;
        if (!state.glyphAtlasFull) {
            state.glyphAtlasFull = true;
            char detail[320];
            std::snprintf(
                detail, sizeof(detail),
                "字形图集满了（已用 %d 格 / 上限 %d×%d，本格需要 %d×%d）：之后"
                "文字改走整段一张纹理",
                state.glyphPacker.SlotCount(), state.glyphPacker.Size(),
                state.glyphPacker.Size(), glyphWidth, glyphHeight);
            LogWarn(detail);
        }
        return result;
    }

    SDL_Rect cell{slot.x, slot.y, slot.width, slot.height};
    bool uploaded = false;
    if (SDL_BlitSurface(surface, nullptr, state.glyphAtlasSurface, &cell)) {
        if (state.glyphAtlas == nullptr) {
            state.glyphAtlas =
                SDL_CreateTextureFromSurface(renderer, state.glyphAtlasSurface);
            if (state.glyphAtlas != nullptr) {
                SDL_SetTextureBlendMode(state.glyphAtlas, SDL_BLENDMODE_BLEND);
                // 图集纹理进账本，并记为不可淘汰的保留字节
                state.glyphAtlasBytes =
                    static_cast<std::uint64_t>(state.glyphAtlasSurface->w)
                    * static_cast<std::uint64_t>(state.glyphAtlasSurface->h)
                    * 4u;
                AddExternalTextureBytes(state.glyphAtlasBytes);
                SetReservedTextureBytes(state.glyphAtlasBytes);
                state.atlasRenderer = renderer;
                uploaded = true;
            }
        } else {
            // 只更新这一格：每贴一个字传 4MB 太贵
            const int pitch = state.glyphAtlasSurface->pitch;
            const auto* base = static_cast<const std::uint8_t*>(
                state.glyphAtlasSurface->pixels);
            uploaded = SDL_UpdateTexture(
                state.glyphAtlas, &cell,
                base + static_cast<std::size_t>(cell.y) * pitch
                    + static_cast<std::size_t>(cell.x) * 4u,
                pitch);
        }
    }
    SDL_DestroySurface(surface);
    if (!uploaded) {
        ++state.glyphStats.failed;
        return result;
    }
    ++state.glyphStats.uploaded;

    result.valid = true;
    result.atlasX = slot.x;
    result.atlasY = slot.y;
    result.width = slot.width;
    result.height = slot.height;
    result.advance = static_cast<float>(textWidth);

    state.glyphs.emplace(key, result);
    return result;
}

GlyphAtlasStats GlyphAtlasSnapshot() {
    const TextState& state = textState();
    GlyphAtlasStats stats = state.glyphStats;
    stats.slots = state.glyphPacker.SlotCount();
    stats.full = state.glyphAtlasFull;
    return stats;
}

SDL_Texture* GlyphAtlasTexture() { return textState().glyphAtlas; }

void SetGlyphAtlasEnabled(bool enabled) {
    textState().glyphAtlasEnabled = enabled;
}

bool IsGlyphAtlasEnabled() { return textState().glyphAtlasEnabled; }

void ReleaseGlyphAtlas() {
    DropGlyphAtlas(true);
}

void PaintText(SDL_Renderer* renderer, const InkingTextRequest& request,
               int width, int height, float magnification, float pixelX,
               float pixelY, const InkingTransformSpec& transform) {
    if (renderer == nullptr || request.Empty() || width <= 0 || height <= 0) {
        return;
    }
    const float mag = magnification > 0.0f ? magnification : 1.0f;

    // 烘字用设备像素、落点用设计单位
    const float ratio = currentRasterRatio(renderer);
    const float rasterScale = mag * ratio;
    const float deviceSize = request.fontSize * rasterScale;
    if (deviceSize < 1.0f) {
        return;
    }

    // 量尺寸与画字用同一个解析后的有效字体 id
    const std::uint32_t fontId =
        ResolveUsableFontAssetId(request.fontAssetId, deviceSize);
    if (fontId == 0) {
        PaintPlaceholder(renderer, request, request.fontSize * mag, pixelX,
                         pixelY, mag);
        return;
    }

    if (textState().glyphAtlasEnabled
        && PaintTextGlyphByGlyph(renderer, request, fontId, deviceSize,
                                 rasterScale, ratio, width, height, mag, pixelX,
                                 pixelY, transform)) {
        return;
    }

    TextureEntry* entry =
        AcquireTextTexture(renderer, request, fontId, deviceSize);
    if (entry == nullptr) {
        PaintPlaceholder(renderer, request, request.fontSize * mag, pixelX,
                         pixelY, mag);
        return;
    }
    // 兜底：渲染器换代而调用方忘了释放时，句柄可能已失效
    float probeWidth = 0.0f;
    float probeHeight = 0.0f;
    if (!SDL_GetTextureSize(entry->texture, &probeWidth, &probeHeight)) {
        return;
    }

    SDL_SetTextureColorMod(entry->texture, InkingColorRed(request.color),
                           InkingColorGreen(request.color),
                           InkingColorBlue(request.color));
    SDL_SetTextureAlphaMod(entry->texture, InkingColorAlpha(request.color));

    NoteImmediateDraw();
    // 纹理比设计字号大 ratio 倍，画出来除回 ratio
    drawTextureTransformed(renderer, entry->texture, request.offsetX,
                           request.offsetY, entry->width / ratio,
                           entry->height / ratio, width, height, mag, pixelX,
                           pixelY, transform);
}

TextStats TextStatsSnapshot() noexcept {
    const TextState& state = textState();
    TextStats stats;
    stats.rasterCapped = state.rasterCapped;
    return stats;
}

bool SetTextRasterCap(float cap) noexcept {
    if (!std::isfinite(cap) || cap <= 0.0f) {
        return false;
    }
    TextState& state = textState();
    const float clamped =
        cap < kMinTextRasterCap ? kMinTextRasterCap
        : (cap > kMaxTextRasterCap ? kMaxTextRasterCap : cap);
    state.rasterCap = clamped;
    // 每次调用都重新武装触顶告警：调用本身就是一次决策
    state.rasterCapReported = false;
    return true;
}

float GetTextRasterCap() noexcept { return textState().rasterCap; }

void ReleaseText() noexcept {
    ReleaseGlyphAtlas();
    ReleaseTextureCache();
    ReleaseFontCache();
}

}  // namespace inking_detail
