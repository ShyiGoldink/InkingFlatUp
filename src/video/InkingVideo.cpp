#include <video/InkingVideo.h>

#include "InkingVideoAssetSource.h"
#include "InkingVideoPlayer.h"

#include <dataStruct/InkingColor.h>
#include <dataStruct/InkingTransform.h>
#include <render/InkingDraw.h>
#include <render/InkingRendererCleanup.h>
#include <render/InkingTextureCache.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace {

void VideoLogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingVideo] WARN %s\n", message.c_str());
}

}  // namespace

// SDL 纹理与渲染状态只住这里；公开头只有 struct InkingVideoRenderState 前向声明
struct InkingVideoRenderState {
    SDL_Texture* texture = nullptr;
    SDL_Renderer* textureRenderer = nullptr;
    int textureWidth = 0;
    int textureHeight = 0;
    std::uint64_t textureBytes = 0;
    std::vector<std::uint8_t> frameBgra;
    int frameWidth = 0;
    int frameHeight = 0;
    bool hasFrame = false;
    bool needsUpload = false;
};

namespace {

// 幂等销毁：纹理 → 记账 → 指针清零；帧数据保留，换新渲染器时重传
void DestroyVideoTexture(InkingVideoRenderState& state) {
    if (state.texture != nullptr) {
        SDL_DestroyTexture(state.texture);
        state.texture = nullptr;
    }
    if (state.textureBytes > 0u) {
        inking_detail::RemoveExternalTextureBytes(state.textureBytes);
        state.textureBytes = 0;
    }
    state.textureRenderer = nullptr;
    state.textureWidth = 0;
    state.textureHeight = 0;
    state.needsUpload = false;
}

void ClearPresentFrame(InkingVideoRenderState& state) {
    state.frameBgra.clear();
    state.frameWidth = 0;
    state.frameHeight = 0;
    state.hasFrame = false;
    state.needsUpload = false;
}

}  // namespace

InkingVideo::InkingVideo(InkingWidget* parent, const InkingVideoData& data)
    : InkingComponent(parent, data),
      _data(data),
      _player(std::make_unique<InkingVideoPlayer>()),
      _render(std::make_unique<InkingVideoRenderState>()) {
    _color = _data.color;
    _player->SetLoop(_data.loop);
    _player->SetVolume(_data.volume);
    _player->SetMuted(_data.muted);
    if (_data.assetId != 0u) {
        std::vector<std::uint8_t> bytes;
        std::string err;
        if (ReadVideoAssetBytes(_data.assetId, bytes, err)) {
            _player->OpenBytes(std::move(bytes), _data.autoplay);
        } else {
            _lastError = err;
            VideoLogWarn(err);
            _data.assetId = 0u;
        }
    }
    inking_detail::RegisterRendererCleanup(this, [this](SDL_Renderer* dying) {
        if (dying == _render->textureRenderer) {
            DestroyVideoTexture(*_render);
        }
    });
}

InkingVideo::~InkingVideo() {
    inking_detail::UnregisterRendererCleanup(this);
    DestroyVideoTexture(*_render);
}

bool InkingVideo::SetAssetId(std::uint32_t assetId) {
    if (assetId == _data.assetId) {
        return false;
    }
    if (assetId == 0u) {
        _player->CloseSource();
        _data.assetId = 0u;
        _lastError.clear();
        ClearPresentFrame(*_render);
        MarkRepaintDirty();
        return true;
    }
    std::vector<std::uint8_t> bytes;
    std::string err;
    if (!ReadVideoAssetBytes(assetId, bytes, err)) {
        _lastError = err;
        VideoLogWarn(err);
        return false;
    }
    _player->OpenBytes(std::move(bytes), _data.autoplay);
    _data.assetId = assetId;
    _lastError.clear();
    ClearPresentFrame(*_render);
    MarkRepaintDirty();
    return true;
}

bool InkingVideo::SetFit(InkingImageFit fit) noexcept {
    if (_data.fit == fit) {
        return false;
    }
    _data.fit = fit;
    MarkRepaintDirty();
    return true;
}

bool InkingVideo::SetLoop(bool loop) {
    if (_data.loop == loop) {
        return false;
    }
    _data.loop = loop;
    _player->SetLoop(loop);
    return true;
}

void InkingVideo::Play() { _player->Play(); }

void InkingVideo::Pause() { _player->Pause(); }

void InkingVideo::Stop() { _player->Stop(); }

void InkingVideo::Seek(float seconds) {
    _player->Seek(static_cast<double>(seconds));
}

void InkingVideo::SetVolume(float volume) {
    _data.volume = std::clamp(volume, 0.0f, 1.0f);
    _player->SetVolume(_data.volume);
}

void InkingVideo::SetMuted(bool muted) {
    _data.muted = muted;
    _player->SetMuted(muted);
}

bool InkingVideo::IsPlaying() const { return _player->IsPlaying(); }

bool InkingVideo::IsFinished() const { return _player->IsFinished(); }

bool InkingVideo::IsOpened() const { return _player->IsOpened(); }

bool InkingVideo::IsAtEnd() const { return _player->IsAtEnd(); }

bool InkingVideo::HasAudioTrack() const { return _player->HasAudioTrack(); }

bool InkingVideo::AssetExists() const {
    return _data.assetId != 0u && IsPlayableVideoAsset(_data.assetId);
}

float InkingVideo::GetPositionSeconds() const {
    return static_cast<float>(_player->GetPositionSeconds());
}

float InkingVideo::GetDurationSeconds() const {
    return static_cast<float>(_player->GetDurationSeconds());
}

int InkingVideo::GetVideoWidth() const { return _player->GetVideoWidth(); }

int InkingVideo::GetVideoHeight() const { return _player->GetVideoHeight(); }

std::string InkingVideo::GetLastError() const { return _lastError; }

std::uint32_t InkingVideo::GetDecodedFrameCount() const {
    return _player->GetDecodedFrameCount();
}

std::uint32_t InkingVideo::GetPresentedFrameCount() const {
    return _player->GetPresentedFrameCount();
}

std::uint32_t InkingVideo::GetDroppedFrameCount() const {
    return _player->GetDroppedFrameCount();
}

bool InkingVideo::HitTest(float worldX, float worldY) const {
    const int width = GetWidth();
    const int height = GetHeight();
    if (width <= 0 || height <= 0) {
        return false;
    }
    const InkingVec2 local = InkingInverseTransform(
        GetSubtreeTransform(), worldX - GetAbsX(), worldY - GetAbsY(),
        static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f);
    return InkingShapeContains(InkingShapeSpec::Rect(), local.x, local.y, width,
                               height);
}

void InkingVideo::onAnimationTick(float deltaSeconds) {
    InkingVideoPlayer& player = *_player;
    if (player.ConsumeOpenedFlag()) {
        opened.Emit();
    }
    player.Tick(static_cast<double>(deltaSeconds));
    _lastError = player.GetLastError();
    if (player.ConsumeFinishedFlag()) {
        finished.Emit();
    }
    InkingVideoPresentFrame frame;
    if (player.TakePresentFrame(frame)) {
        InkingVideoRenderState& state = *_render;
        state.frameBgra = std::move(frame.bgra);
        state.frameWidth = frame.width;
        state.frameHeight = frame.height;
        state.hasFrame = frame.width > 0 && frame.height > 0
            && !state.frameBgra.empty();
        state.needsUpload = true;
    }
}

void InkingVideo::onRender(float pixelX, float pixelY) const {
    SDL_Renderer* renderer = inking_detail::currentRenderer();
    if (renderer == nullptr) {
        return;
    }
    InkingVideoRenderState& state = *_render;
    if (state.texture != nullptr
        && (state.textureRenderer != renderer
            || state.textureWidth != state.frameWidth
            || state.textureHeight != state.frameHeight)) {
        DestroyVideoTexture(state);
    }
    if (state.texture == nullptr && state.frameWidth > 0 && state.frameHeight > 0) {
        state.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888,
                                          SDL_TEXTUREACCESS_STREAMING,
                                          state.frameWidth, state.frameHeight);
        if (state.texture != nullptr) {
            state.textureRenderer = renderer;
            state.textureWidth = state.frameWidth;
            state.textureHeight = state.frameHeight;
            state.textureBytes = static_cast<std::uint64_t>(state.frameWidth)
                * static_cast<std::uint64_t>(state.frameHeight) * 4u;
            inking_detail::AddExternalTextureBytes(state.textureBytes);
            state.needsUpload = true;
        }
    }
    if (state.texture != nullptr && state.needsUpload && !state.frameBgra.empty()) {
        SDL_UpdateTexture(state.texture, nullptr, state.frameBgra.data(),
                          state.frameWidth * 4);
        state.needsUpload = false;
    }
    if (state.texture != nullptr && state.hasFrame) {
        const float mag = GetMagnification() > 0.0f ? GetMagnification() : 1.0f;
        InkingImageFitSpec spec;
        spec.fit = _data.fit;
        spec.frameWidth = static_cast<float>(GetWidth()) * mag;
        spec.frameHeight = static_cast<float>(GetHeight()) * mag;
        spec.imageWidth = static_cast<float>(state.textureWidth);
        spec.imageHeight = static_cast<float>(state.textureHeight);
        // tint 只借兜底色的 alpha、RGB 归白：fillShapeTextured 的顶点色会乘进画面
        const std::uint32_t tint =
            (static_cast<std::uint32_t>(InkingColorAlpha(GetColor())) << 24)
            | 0x00FFFFFFu;
        inking_detail::fillShapeTextured(renderer, InkingShapeSpec::Rect(),
                                         GetWidth(), GetHeight(), mag, pixelX,
                                         pixelY, InkingTransformSpec{},
                                         state.texture, spec, tint);
        return;
    }
    inking_detail::FillDefaultRect(*this, pixelX, pixelY);
}
