#include <prefab/InkingButton.h>

#include <InkingConfig.h>
#include <render/InkingDraw.h>

#include <SDL3/SDL.h>

#include <utility>

#include "../image/InkingImageCommon.h"
#include "../text/InkingTextRenderCommon.h"

namespace {

// 主题三态底色：字段为 0 时的默认（见 InkingConfig::ColorKey 注释）
std::uint32_t ThemeColorFor(InkingThreeState state) noexcept {
    switch (state) {
        case InkingThreeState::Pressed:
            return InkingConfig::Color(ColorKey::Accent);
        case InkingThreeState::Hover:
            return InkingConfig::Color(ColorKey::SurfaceHigh);
        case InkingThreeState::Normal:
        default:
            return InkingConfig::Color(ColorKey::SurfaceLow);
    }
}

// 主题三态文字色：字段为 0 时的默认
std::uint32_t ThemeTextColorFor(InkingThreeState state) noexcept {
    switch (state) {
        case InkingThreeState::Pressed:
            return InkingConfig::Color(ColorKey::TextOnAccent);
        case InkingThreeState::Hover:
        case InkingThreeState::Normal:
        default:
            return InkingConfig::Color(ColorKey::TextPrimary);
    }
}

}  // namespace

InkingButton::InkingButton(InkingWidget* parent, const InkingButtonData& data)
    : InkingImage(parent, data), _buttonData(data) {
    _buttonData.text = InkingSanitizeSingleLine(std::move(_buttonData.text));
    _color = _buttonData.color;
}

InkingButton::InkingButton(InkingWidget* parent, std::string text)
    : InkingButton(parent, InkingButtonData{}) {
    SetText(std::move(text));
}

bool InkingButton::SetText(std::string text) noexcept {
    std::string cleaned = InkingSanitizeSingleLine(std::move(text));
    if (cleaned == _buttonData.text) {
        return false;
    }
    _buttonData.text = std::move(cleaned);
    MarkRepaintDirty();
    return true;
}

bool InkingButton::SetTextColor(std::uint32_t color) noexcept {
    if (color == _buttonData.textColor) {
        return false;
    }
    _buttonData.textColor = color;
    MarkRepaintDirty();
    return true;
}

bool InkingButton::SetColor(std::uint32_t color) noexcept {
    if (color == _buttonData.color) {
        return false;
    }
    _buttonData.color = color;
    _color = color;
    MarkRepaintDirty();
    return true;
}

bool InkingButton::SetFontSize(float fontSize) noexcept {
    if (fontSize <= 0.0f || fontSize == _buttonData.fontSize) {
        return false;
    }
    _buttonData.fontSize = fontSize;
    MarkRepaintDirty();
    return true;
}

bool InkingButton::SetFontAssetId(std::uint32_t fontAssetId) noexcept {
    if (fontAssetId == _buttonData.fontAssetId) {
        return false;
    }
    _buttonData.fontAssetId = fontAssetId;
    MarkRepaintDirty();
    return true;
}

bool InkingButton::SetImage(std::uint32_t assetId, InkingImageFit fit) noexcept {
    const bool assetChanged = SetAssetId(assetId);
    const bool fitChanged = SetFit(fit);
    return assetChanged || fitChanged;
}

bool InkingButton::SetAssetId(std::uint32_t assetId) noexcept {
    return InkingImageSetAssetId(*this, _buttonData, assetId);
}

bool InkingButton::SetFit(InkingImageFit fit) noexcept {
    return InkingImageSetFit(*this, _buttonData, fit);
}

bool InkingButton::SetShape(const InkingShapeSpec& shape) noexcept {
    if (InkingShapeSpecEqual(shape, _buttonData.shape)) {
        return false;
    }
    _buttonData.shape = shape;
    MarkRepaintDirty();
    MarkHitDirty();
    return true;
}

void InkingButton::SetClicked(InkingEvent<>::Handler handler) {
    if (_clickedToken != 0) {
        clickedEvent.Unsubscribe(_clickedToken);
        _clickedToken = 0;
    }
    if (handler) {
        _clickedToken = clickedEvent.Subscribe(std::move(handler));
    }
}

void InkingButton::onClicked() {
    clickedEvent.Emit();
}

std::uint32_t InkingButton::ResolveColor() const noexcept {
    return _buttonData.color != 0 ? _buttonData.color : ThemeColorFor(GetState());
}

std::uint32_t InkingButton::ResolveTextColor() const noexcept {
    return _buttonData.textColor != 0 ? _buttonData.textColor
                                      : ThemeTextColorFor(GetState());
}

void InkingButton::ActiveHitGeometry(InkingShapeSpec& shape, int& width,
                                     int& height) const noexcept {
    if (GetState() != InkingThreeState::Normal && _hoverGeometryValid) {
        shape = _hoverShape;
        width = _hoverWidth;
        height = _hoverHeight;
        return;
    }
    shape = _buttonData.shape;
    width = GetWidth();
    height = GetHeight();
}

void InkingButton::onRender(float pixelX, float pixelY) const {
    SDL_Renderer* renderer = inking_detail::currentRenderer();
    if (renderer == nullptr) {
        return;
    }
    const int width = GetWidth();
    const int height = GetHeight();
    if (width <= 0 || height <= 0) {
        return;
    }
    const float magnification = GetMagnification();
    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const InkingTransformSpec transform = CombineWithExternal(InkingTransformSpec{});
    const bool painted = InkingPaintImageByAssetId(
        renderer, _buttonData.assetId, _buttonData.shape, width, height,
        mag, pixelX, pixelY, transform, _buttonData.fit, 0xFFFFFFFFu);
    if (!painted) {
        inking_detail::fillShape(renderer, _buttonData.shape, width, height,
                                 mag, pixelX, pixelY, transform, ResolveColor());
    }
    InkingSingleLineDrawParams params;
    params.text = _buttonData.text;
    params.fontSize = _buttonData.fontSize;
    params.fontAssetId = _buttonData.fontAssetId;
    params.color = ResolveTextColor();
    params.alignH = InkingTextAlignH::Center;
    params.alignV = InkingTextAlignV::Middle;
    params.pixelX = pixelX;
    params.pixelY = pixelY;
    params.width = width;
    params.height = height;
    params.transform = transform;
    InkingPaintAlignedSingleLine(renderer, params, _measureCache);
}

void InkingButton::onPointerHover(bool hover) {
    SetHovered(hover);
}

void InkingButton::onPointerPress(InkingPointerButton button, bool press) {
    if (button != InkingPointerButton::Primary) {
        return;
    }
    SetPressed(press);
}

void InkingButton::onPointerClick(InkingPointerButton button, float, float) {
    if (button != InkingPointerButton::Primary) {
        return;
    }
    onClicked();
}

void InkingButton::onStateTransition() noexcept {
    if (GetState() == InkingThreeState::Normal) {
        _hoverGeometryValid = false;
    } else if (!_hoverGeometryValid) {
        // 进入悬停/按下（之前是普通态）：拍下此刻几何作为滞回判定框
        _hoverShape = _buttonData.shape;
        _hoverWidth = GetWidth();
        _hoverHeight = GetHeight();
        _hoverGeometryValid = true;
    }
    MarkRepaintDirty();
}

InkingShapeBounds InkingButton::GetHitEnvelope() const {
    const InkingShapeBounds current =
        InkingGetShapeBounds(_buttonData.shape, GetWidth(), GetHeight());
    if (!_hoverGeometryValid) {
        return current;
    }
    const InkingShapeBounds snapshot =
        InkingGetShapeBounds(_hoverShape, _hoverWidth, _hoverHeight);
    const float left = current.x < snapshot.x ? current.x : snapshot.x;
    const float top = current.y < snapshot.y ? current.y : snapshot.y;
    const float rightCurrent = current.x + current.width;
    const float rightSnapshot = snapshot.x + snapshot.width;
    const float right = rightCurrent > rightSnapshot ? rightCurrent : rightSnapshot;
    const float bottomCurrent = current.y + current.height;
    const float bottomSnapshot = snapshot.y + snapshot.height;
    const float bottom = bottomCurrent > bottomSnapshot ? bottomCurrent : bottomSnapshot;
    return InkingShapeBounds{left, top, right - left, bottom - top};
}

bool InkingButton::HitTest(float worldX, float worldY) const {
    // 滞回：普通态按当前几何判定；悬停/按下态按进入时拍下的快照几何判定，
    // 这样 hover 中把按钮改小不会因指针立刻出界而抖振（快照回普通态清空）。
    InkingShapeSpec shape = _buttonData.shape;
    int width = GetWidth();
    int height = GetHeight();
    ActiveHitGeometry(shape, width, height);
    if (width <= 0 || height <= 0) {
        return false;
    }
    return InkingShapeContains(shape, worldX - GetAbsX(), worldY - GetAbsY(),
                               width, height);
}

InkingCursorShape InkingButton::GetCursorShape() const noexcept {
    return InkingCursorShape::Hand;
}

bool InkingButton::Activate() {
    onClicked();
    return true;
}
