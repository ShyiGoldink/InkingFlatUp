#include <prefab/InkingButton.h>

#include <render/InkingDraw.h>

#include <SDL3/SDL.h>

#include <utility>

#include "../image/InkingImageCommon.h"
#include "../text/InkingTextRenderCommon.h"

namespace {

bool SameStateStyle(const InkingButtonStateStyle& a, const InkingButtonStateStyle& b) noexcept {
    return a.color == b.color && InkingSameTransform(a.transform, b.transform)
        && a.width == b.width && a.height == b.height;
}

bool SameThreeState(const InkingButtonThreeState& a, const InkingButtonThreeState& b) noexcept {
    return SameStateStyle(a.normal, b.normal) && SameStateStyle(a.hover, b.hover)
        && SameStateStyle(a.pressed, b.pressed) && a.transitionSeconds == b.transitionSeconds;
}

bool SameGeometry(const InkingButtonThreeState& a, const InkingButtonThreeState& b) noexcept {
    return InkingSameTransform(a.normal.transform, b.normal.transform)
        && InkingSameTransform(a.hover.transform, b.hover.transform)
        && InkingSameTransform(a.pressed.transform, b.pressed.transform)
        && a.normal.width == b.normal.width && a.normal.height == b.normal.height
        && a.hover.width == b.hover.width && a.hover.height == b.hover.height
        && a.pressed.width == b.pressed.width && a.pressed.height == b.pressed.height;
}

int RoundSize(float value) noexcept {
    return value > 0.0f ? static_cast<int>(value + 0.5f) : 0;
}

}  // namespace

InkingButton::InkingButton(InkingWidget* parent, const InkingButtonData& data)
    : InkingImage(parent, data), _buttonData(data) {
    _buttonData.text = InkingSanitizeSingleLine(std::move(_buttonData.text));
    _color = _buttonData.color;
    _displayColor = TargetColor(InkingThreeState::Normal);
    _displayTransform = StyleFor(InkingThreeState::Normal).transform;
    _displayWidth = TargetWidth(InkingThreeState::Normal);
    _displayHeight = TargetHeight(InkingThreeState::Normal);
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

bool InkingButton::SetThreeState(const InkingButtonThreeState& threeState) noexcept {
    if (SameThreeState(threeState, _buttonData.threeState)) {
        return false;
    }
    const InkingButtonThreeState previous = _buttonData.threeState;
    _buttonData.threeState = threeState;
    if (!SameGeometry(previous, threeState)) {
        MarkHitDirty();
    }
    if (ApplyCurrentTarget()) {
        MarkRepaintDirty();
    }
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

void InkingButton::onRender(float pixelX, float pixelY) const {
    SDL_Renderer* renderer = inking_detail::currentRenderer();
    if (renderer == nullptr) {
        return;
    }
    const int boxWidth = DisplayWidthInt();
    const int boxHeight = DisplayHeightInt();
    if (boxWidth <= 0 || boxHeight <= 0) {
        return;
    }
    const float magnification = GetMagnification();
    const float mag = magnification > 0.0f ? magnification : 1.0f;
    const InkingTransformSpec transform = CombineWithExternal(_displayTransform);
    const bool painted = InkingPaintImageByAssetId(
        renderer, _buttonData.assetId, _buttonData.shape, boxWidth, boxHeight,
        mag, pixelX, pixelY, transform, _buttonData.fit, 0xFFFFFFFFu);
    if (!painted) {
        inking_detail::fillShape(renderer, _buttonData.shape, boxWidth, boxHeight,
                                 mag, pixelX, pixelY, transform, _displayColor);
    }
    InkingSingleLineDrawParams params;
    params.text = _buttonData.text;
    params.fontSize = _buttonData.fontSize;
    params.fontAssetId = _buttonData.fontAssetId;
    params.color = _buttonData.textColor;
    params.alignH = InkingTextAlignH::Center;
    params.alignV = InkingTextAlignV::Middle;
    params.pixelX = pixelX;
    params.pixelY = pixelY;
    params.width = boxWidth;
    params.height = boxHeight;
    params.transform = transform;
    InkingPaintAlignedSingleLine(renderer, params, _measureCache);
}

void InkingButton::onAnimationTick(float deltaSeconds) {
    if (Advance(deltaSeconds)) {
        MarkRepaintDirty();
    }
}

void InkingButton::onSizeChanged() {
    if (_transitioning) {
        return;
    }
    _displayWidth = TargetWidth(_state);
    _displayHeight = TargetHeight(_state);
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

InkingShapeBounds InkingButton::GetHitEnvelope() const {
    bool hasBounds = false;
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const auto state = static_cast<InkingThreeState>(i);
        int width = 0;
        int height = 0;
        InkingTransformSpec transform{};
        StateGeometry(state, width, height, transform);
        if (width <= 0 || height <= 0) {
            continue;
        }
        const InkingShapeBounds bounds = InkingGetShapeBounds(_buttonData.shape, width, height);
        const float centerX = static_cast<float>(width) * 0.5f;
        const float centerY = static_cast<float>(height) * 0.5f;
        const float left = bounds.x;
        const float top = bounds.y;
        const float right = bounds.x + bounds.width;
        const float bottom = bounds.y + bounds.height;
        const InkingVec2 corners[4] = {
            InkingApplyTransform(transform, left, top, centerX, centerY),
            InkingApplyTransform(transform, right, top, centerX, centerY),
            InkingApplyTransform(transform, left, bottom, centerX, centerY),
            InkingApplyTransform(transform, right, bottom, centerX, centerY)};
        float stateMinX = corners[0].x;
        float stateMinY = corners[0].y;
        float stateMaxX = corners[0].x;
        float stateMaxY = corners[0].y;
        for (int k = 1; k < 4; ++k) {
            if (corners[k].x < stateMinX) {
                stateMinX = corners[k].x;
            }
            if (corners[k].x > stateMaxX) {
                stateMaxX = corners[k].x;
            }
            if (corners[k].y < stateMinY) {
                stateMinY = corners[k].y;
            }
            if (corners[k].y > stateMaxY) {
                stateMaxY = corners[k].y;
            }
        }
        if (!hasBounds) {
            minX = stateMinX;
            minY = stateMinY;
            maxX = stateMaxX;
            maxY = stateMaxY;
            hasBounds = true;
            continue;
        }
        if (stateMinX < minX) {
            minX = stateMinX;
        }
        if (stateMaxX > maxX) {
            maxX = stateMaxX;
        }
        if (stateMinY < minY) {
            minY = stateMinY;
        }
        if (stateMaxY > maxY) {
            maxY = stateMaxY;
        }
    }
    if (!hasBounds) {
        return InkingShapeBounds{0.0f, 0.0f, static_cast<float>(GetWidth()),
                                 static_cast<float>(GetHeight())};
    }
    return InkingShapeBounds{minX, minY, maxX - minX, maxY - minY};
}

bool InkingButton::HitTest(float worldX, float worldY) const {
    // 滞回命中：常态只认常态几何——三态并集会比可见按钮大一圈，
    // 指针还没摸到就触发 hover（常态态命中区外扩成隐形环）；
    // 已进入 hover/pressed 后改用三态并集，外扩的环稳住缩放态，
    // 指针停在边缘不会在两态之间抖动。GetHitEnvelope 仍返回三态并集，
    // 作为命中索引的保守包络不受影响。
    const bool onlyNormalGeometry = _state == InkingThreeState::Normal;
    const float absX = GetAbsX();
    const float absY = GetAbsY();
    for (int i = 0; i < 3; ++i) {
        const auto state = static_cast<InkingThreeState>(i);
        if (onlyNormalGeometry && state != InkingThreeState::Normal) {
            continue;
        }
        int width = 0;
        int height = 0;
        InkingTransformSpec transform{};
        StateGeometry(state, width, height, transform);
        if (width <= 0 || height <= 0) {
            continue;
        }
        const InkingVec2 local = InkingInverseTransform(
            transform, worldX - absX, worldY - absY,
            static_cast<float>(width) * 0.5f, static_cast<float>(height) * 0.5f);
        if (InkingShapeContains(_buttonData.shape, local.x, local.y, width, height)) {
            return true;
        }
    }
    return false;
}

InkingCursorShape InkingButton::GetCursorShape() const noexcept {
    return InkingCursorShape::Hand;
}

bool InkingButton::Activate() {
    onClicked();
    return true;
}

bool InkingButton::SetHovered(bool hovered) noexcept {
    if (_hovered == hovered) {
        return false;
    }
    _hovered = hovered;
    return UpdateStateFromInput();
}

bool InkingButton::SetPressed(bool pressed) noexcept {
    if (_pressed == pressed) {
        return false;
    }
    _pressed = pressed;
    return UpdateStateFromInput();
}

InkingThreeState InkingButton::GetState() const noexcept {
    return _state;
}

std::uint32_t InkingButton::GetDisplayColor() const noexcept {
    return _displayColor;
}

const InkingTransformSpec& InkingButton::GetDisplayTransform() const noexcept {
    return _displayTransform;
}

InkingVec2 InkingButton::GetDisplaySize() const noexcept {
    return InkingVec2{_displayWidth, _displayHeight};
}

bool InkingButton::Advance(float deltaSeconds) noexcept {
    if (!_transitioning) {
        return false;
    }
    const std::uint32_t previousColor = _displayColor;
    const InkingTransformSpec previousTransform = _displayTransform;
    const float previousWidth = _displayWidth;
    const float previousHeight = _displayHeight;
    _transitionElapsed += deltaSeconds > 0.0f ? deltaSeconds : 0.0f;
    const std::uint32_t targetColor = TargetColor(_state);
    const InkingTransformSpec targetTransform = StyleFor(_state).transform;
    const float targetWidth = TargetWidth(_state);
    const float targetHeight = TargetHeight(_state);
    if (_transitionElapsed >= _transitionDuration) {
        _displayColor = targetColor;
        _displayTransform = targetTransform;
        _displayWidth = targetWidth;
        _displayHeight = targetHeight;
        _transitioning = false;
        _transitionElapsed = 0.0f;
        _transitionDuration = 0.0f;
    } else {
        const float k = _transitionElapsed / _transitionDuration;
        _displayColor = InkingMixColor(_fromColor, targetColor, k);
        _displayTransform = InkingLerpTransform(_fromTransform, targetTransform, k);
        _displayWidth = _fromWidth + (targetWidth - _fromWidth) * k;
        _displayHeight = _fromHeight + (targetHeight - _fromHeight) * k;
    }
    return _displayColor != previousColor
        || !InkingSameTransform(_displayTransform, previousTransform)
        || _displayWidth != previousWidth || _displayHeight != previousHeight;
}

const InkingButtonStateStyle& InkingButton::StyleFor(InkingThreeState state) const noexcept {
    switch (state) {
        case InkingThreeState::Hover:
            return _buttonData.threeState.hover;
        case InkingThreeState::Pressed:
            return _buttonData.threeState.pressed;
        case InkingThreeState::Normal:
        default:
            return _buttonData.threeState.normal;
    }
}

std::uint32_t InkingButton::TargetColor(InkingThreeState state) const noexcept {
    const InkingButtonStateStyle& style = StyleFor(state);
    return style.color != 0 ? style.color : _buttonData.color;
}

float InkingButton::TargetWidth(InkingThreeState state) const noexcept {
    const float configured = StyleFor(state).width;
    return configured > 0.0f ? configured : static_cast<float>(GetWidth());
}

float InkingButton::TargetHeight(InkingThreeState state) const noexcept {
    const float configured = StyleFor(state).height;
    return configured > 0.0f ? configured : static_cast<float>(GetHeight());
}

void InkingButton::StateGeometry(InkingThreeState state, int& width, int& height,
                                 InkingTransformSpec& transform) const noexcept {
    const InkingButtonStateStyle& style = StyleFor(state);
    const float configuredWidth =
        style.width > 0.0f ? style.width : static_cast<float>(GetWidth());
    const float configuredHeight =
        style.height > 0.0f ? style.height : static_cast<float>(GetHeight());
    width = RoundSize(configuredWidth);
    height = RoundSize(configuredHeight);
    transform = CombineWithExternal(style.transform);
}

bool InkingButton::UpdateStateFromInput() noexcept {
    const InkingThreeState next = _pressed ? InkingThreeState::Pressed
        : (_hovered ? InkingThreeState::Hover : InkingThreeState::Normal);
    if (next == _state) {
        return false;
    }
    _state = next;
    if (ApplyCurrentTarget()) {
        MarkRepaintDirty();
    }
    return true;
}

bool InkingButton::ApplyCurrentTarget() noexcept {
    const std::uint32_t targetColor = TargetColor(_state);
    const InkingTransformSpec targetTransform = StyleFor(_state).transform;
    const float targetWidth = TargetWidth(_state);
    const float targetHeight = TargetHeight(_state);
    const bool displayChanged = _displayColor != targetColor
        || !InkingSameTransform(_displayTransform, targetTransform)
        || _displayWidth != targetWidth || _displayHeight != targetHeight;
    const float duration = _buttonData.threeState.transitionSeconds;
    if (duration <= 0.0f || !displayChanged) {
        _transitioning = false;
        _transitionElapsed = 0.0f;
        _transitionDuration = 0.0f;
        _displayColor = targetColor;
        _displayTransform = targetTransform;
        _displayWidth = targetWidth;
        _displayHeight = targetHeight;
        return displayChanged;
    }
    _fromColor = _displayColor;
    _fromTransform = _displayTransform;
    _fromWidth = _displayWidth;
    _fromHeight = _displayHeight;
    _transitioning = true;
    _transitionElapsed = 0.0f;
    _transitionDuration = duration;
    return true;
}

int InkingButton::DisplayWidthInt() const noexcept {
    return RoundSize(_displayWidth);
}

int InkingButton::DisplayHeightInt() const noexcept {
    return RoundSize(_displayHeight);
}
