#include <component/InkingComponent.h>

#include <detail/InkingGeometry.h>
#include <render/InkingBatch.h>
#include <render/InkingDraw.h>

#include <cmath>
#include <memory>

namespace inking_detail {

void FillDefaultRect(const InkingWidget& node, float pixelX, float pixelY) {
    // 仅由 InkingComponent::onRender 调用，节点必为 InkingComponent。
    const InkingComponent& component = static_cast<const InkingComponent&>(node);
    const float mag = component.GetMagnification();
    fillShape(currentRenderer(), InkingShapeSpec::Rect(), component.GetWidth(),
              component.GetHeight(), mag > 0.0f ? mag : 1.0f, pixelX, pixelY,
              InkingTransformSpec{}, component.GetColor());
}

}  // namespace inking_detail

InkingComponent::~InkingComponent() = default;

InkingComponent::InkingComponent(InkingWidget* parent,
                                 const InkingAnchorData& data)
    : InkingWidget(parent, data, Tag::Component) {}

InkingShapeBounds InkingComponent::GetSubtreeClipBounds() const noexcept {
    return InkingShapeBounds{0.0f, 0.0f, static_cast<float>(_width),
                             static_cast<float>(_height)};
}

InkingTransformSpec InkingComponent::GetClipTransform() const noexcept {
    return GetSubtreeTransform();
}

bool InkingComponent::HitTest(float /*worldX*/, float /*worldY*/) const {
    return false;
}

InkingCursorShape InkingComponent::GetCursorShape() const noexcept {
    return InkingCursorShape::Default;
}

InkingShapeBounds InkingComponent::GetHitEnvelope() const {
    return InkingShapeBounds{0.0f, 0.0f, static_cast<float>(_width),
                             static_cast<float>(_height)};
}

void InkingComponent::SetHitPassThrough(bool passThrough) noexcept {
    _hitPassThrough = passThrough;
}

bool InkingComponent::IsHitPassThrough() const noexcept {
    return _hitPassThrough;
}

void InkingComponent::SetSingleFocus() {
    onTreeBubble(InkingTreeBubble::SingleFocusRequest, this);
}

bool InkingComponent::SetDisplayTransform(
    const InkingTransformSpec& transform) noexcept {
    if (!AcceptsExternalTransform()) {
        ++_displayTransformRejected;
        return false;
    }
    if (InkingSameTransform(_displayTransform, transform)) {
        return false;
    }
    _displayTransform = transform;
    ++_displayTransformRevision;
    MarkHitDirty();
    MarkRepaintDirty();
    return true;
}

bool InkingComponent::ClearDisplayTransform() noexcept {
    if (_displayTransform.IsIdentity()) {
        return false;
    }
    return SetDisplayTransform(InkingTransformSpec{});
}

const InkingTransformSpec& InkingComponent::GetExternalTransform()
    const noexcept {
    return _displayTransform;
}

InkingTransformSpec InkingComponent::CombineWithExternal(
    const InkingTransformSpec& own) const noexcept {
    if (_displayTransform.IsIdentity()) {
        return own;
    }
    if (own.IsIdentity()) {
        return _displayTransform;
    }

    const float radians =
        _displayTransform.rotate * inking_detail::kTransformDegToRad;
    const float cosA = std::cos(radians);
    const float sinA = std::sin(radians);

    InkingTransformSpec out;
    out.scale = _displayTransform.scale * own.scale;
    out.rotate = _displayTransform.rotate + own.rotate;
    out.translateX = _displayTransform.scale
                           * (own.translateX * cosA - own.translateY * sinA)
                       + _displayTransform.translateX;
    out.translateY = _displayTransform.scale
                           * (own.translateX * sinA + own.translateY * cosA)
                       + _displayTransform.translateY;
    return out;
}

bool InkingComponent::AcceptsExternalTransform() const noexcept {
    return false;
}

std::uint64_t InkingComponent::GetDisplayTransformRevision()
    const noexcept {
    return _displayTransformRevision;
}

std::uint64_t InkingComponent::GetDisplayTransformRejectedCount()
    const noexcept {
    return _displayTransformRejected;
}

std::uint32_t InkingComponent::GetColor() const noexcept {
    return _color;
}

void InkingComponent::SubmitToRenderer(SDL_Renderer* renderer, float absX,
                                       float absY) const {
    if (renderer == nullptr) {
        return;
    }
    const float scale = BeginRenderSlots(renderer);
    onRender(absX * scale, absY * scale);
    EndRenderSlots();
}

void InkingComponent::SubmitDecorationToRenderer(SDL_Renderer* renderer,
                                                 float absX,
                                                 float absY) const {
    if (renderer == nullptr) {
        return;
    }
    const float scale = BeginRenderSlots(renderer);
    onRenderDecoration(absX * scale, absY * scale);
    EndRenderSlots();
}

void InkingComponent::onRender(float pixelX, float pixelY) const {
    inking_detail::FillDefaultRect(*this, pixelX, pixelY);
}

void InkingComponent::onRenderDecoration(float /*pixelX*/,
                                         float /*pixelY*/) const {}

float InkingComponent::BeginRenderSlots(SDL_Renderer* renderer) const {
    const float mag = GetMagnification();
    const float scale = mag > 0.0f ? mag : 1.0f;
    inking_detail::currentRendererSlot() = renderer;

    InkingAffine ancestor = inking_detail::AncestorAffine(*this);
    ancestor.tx *= scale;
    ancestor.ty *= scale;
    inking_detail::currentAncestorAffineSlot() = ancestor;

    inking_detail::SetCurrentNode(_vertexCache.get());
    return scale;
}

void InkingComponent::EndRenderSlots() const {
    inking_detail::SetCurrentNode(nullptr);
    inking_detail::currentAncestorAffineSlot() = InkingAffine{};
    inking_detail::currentRendererSlot() = nullptr;
}
