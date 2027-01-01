#include <render/InkingBatch.h>

#include <render/InkingDraw.h>

#include <cmath>

namespace inking_detail {

namespace {

//单批顶点上限，超出就切批
constexpr std::size_t kMaxBatchVertices = 16384;

struct FrameState {
    SDL_Renderer* renderer = nullptr;
    VertexCacheSlot* node = nullptr;
    std::vector<SDL_Vertex> vertices;
    std::vector<int> indices;
    //当前批次绑定的纹理，nullptr 表示纯色几何
    SDL_Texture* texture = nullptr;
    bool active = false;
};

FrameState& state() {
    static FrameState instance;
    return instance;
}

BatchStats& counters() {
    static BatchStats instance;
    return instance;
}

bool& imageBatching() {
    static bool enabled = true;
    return enabled;
}

}  // namespace

BatchStats BatchStatsSnapshot() noexcept { return counters(); }

void SetImageBatchingEnabled(bool enabled) noexcept {
    imageBatching() = enabled;
}

bool ImageBatchingEnabled() noexcept { return imageBatching(); }

void SetCurrentNode(VertexCacheSlot* slot) noexcept { state().node = slot; }

VertexCacheSlot* CurrentNode() noexcept { return state().node; }

void BeginFrame(SDL_Renderer* renderer) noexcept {
    FrameState& frame = state();
    frame.renderer = renderer;
    frame.active = renderer != nullptr;
    frame.node = nullptr;
    frame.texture = nullptr;
    frame.vertices.clear();
    frame.indices.clear();
}

void EndFrame() noexcept {
    FlushGeometry();
    FrameState& frame = state();
    frame.node = nullptr;
    frame.texture = nullptr;
    frame.renderer = nullptr;
    frame.active = false;
}

void FlushGeometry() noexcept {
    FrameState& frame = state();
    if (frame.renderer == nullptr || frame.vertices.empty()) {
        frame.vertices.clear();
        frame.indices.clear();
        frame.texture = nullptr;
        return;
    }
    ++counters().geometrySubmissions;
    ++counters().batchFlushes;
    if (frame.texture != nullptr) {
        ++counters().textureDraws;
    }
    SDL_RenderGeometry(frame.renderer, frame.texture, frame.vertices.data(),
                       static_cast<int>(frame.vertices.size()),
                       frame.indices.data(),
                       static_cast<int>(frame.indices.size()));
    frame.vertices.clear();
    frame.indices.clear();
    frame.texture = nullptr;
}

namespace {

void AppendVertices(const SDL_Vertex* vertices, std::size_t vertexCount,
                    const int* indices, std::size_t indexCount, float pixelX,
                    float pixelY) {
    FrameState& frame = state();
    if (frame.vertices.size() + vertexCount > kMaxBatchVertices) {
        ++counters().batchSplits;
        FlushGeometry();
    }

    const int base = static_cast<int>(frame.vertices.size());
    frame.vertices.reserve(frame.vertices.size() + vertexCount);
    for (std::size_t i = 0; i < vertexCount; ++i) {
        frame.vertices.push_back(vertices[i]);
    }
    ApplyAncestorAffineToVertices(frame.vertices.data() + base, vertexCount,
                                  pixelX, pixelY);

    frame.indices.reserve(frame.indices.size() + indexCount);
    for (std::size_t i = 0; i < indexCount; ++i) {
        frame.indices.push_back(base + indices[i]);
    }
}

}  // namespace

void ApplyAncestorAffineToVertices(SDL_Vertex* vertices, std::size_t vertexCount,
                                   float pixelX, float pixelY) noexcept {
    if (vertices == nullptr) {
        return;
    }
    const InkingAffine ancestor = currentAncestorAffine();
    for (std::size_t i = 0; i < vertexCount; ++i) {
        const float x = vertices[i].position.x + pixelX;
        const float y = vertices[i].position.y + pixelY;
        vertices[i].position.x = ancestor.a * x - ancestor.b * y + ancestor.tx;
        vertices[i].position.y = ancestor.a * y + ancestor.b * x + ancestor.ty;
    }
}

void AppendLocalGeometry(const SDL_Vertex* vertices, std::size_t vertexCount,
                         const int* indices, std::size_t indexCount,
                         float pixelX, float pixelY, bool reused) {
    if (vertices == nullptr || indices == nullptr || vertexCount == 0
        || indexCount == 0) {
        return;
    }
    if (reused) {
        ++counters().vertexReuses;
    } else {
        ++counters().vertexRebuilds;
    }
    FrameState& frame = state();
    if (frame.texture != nullptr) {
        FlushGeometry();
    }
    AppendVertices(vertices, vertexCount, indices, indexCount, pixelX, pixelY);
}

void AppendTexturedGeometry(SDL_Texture* texture, const SDL_Vertex* vertices,
                            std::size_t vertexCount, const int* indices,
                            std::size_t indexCount, float pixelX,
                            float pixelY) {
    if (texture == nullptr || vertices == nullptr || indices == nullptr
        || vertexCount == 0 || indexCount == 0) {
        return;
    }
    ++counters().vertexRebuilds;
    FrameState& frame = state();
    if (frame.texture != texture) {
        FlushGeometry();
        if (frame.renderer != nullptr) {
            frame.texture = texture;
        }
    }
    AppendVertices(vertices, vertexCount, indices, indexCount, pixelX, pixelY);
}

void NoteImmediateDraw() noexcept {
    ++counters().textureSubmissions;
    FlushGeometry();
}

void SetClipRect(SDL_Renderer* renderer, const InkingShapeBounds& deviceRect) noexcept {
    FlushGeometry();
    if (renderer == nullptr) {
        return;
    }
    SDL_Rect rect{};
    rect.x = static_cast<int>(std::floor(deviceRect.x));
    rect.y = static_cast<int>(std::floor(deviceRect.y));
    const int right = static_cast<int>(std::ceil(deviceRect.x + deviceRect.width));
    const int bottom = static_cast<int>(std::ceil(deviceRect.y + deviceRect.height));
    rect.w = right - rect.x;
    rect.h = bottom - rect.y;
    if (rect.w < 0) {
        rect.w = 0;
    }
    if (rect.h < 0) {
        rect.h = 0;
    }
    SDL_SetRenderClipRect(renderer, &rect);
}

void ClearClipRect(SDL_Renderer* renderer) noexcept {
    FlushGeometry();
    if (renderer != nullptr) {
        SDL_SetRenderClipRect(renderer, nullptr);
    }
}

}  // namespace inking_detail
