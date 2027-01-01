#include <detail/InkingGeometry.h>

#include <widget/InkingWidget.h>

namespace inking_detail {

InkingAffine AncestorAffine(const InkingWidget& node) noexcept {
    const InkingWidget* parent = node.GetParent();
    if (parent == nullptr) {
        return InkingAffine{};
    }
    const InkingAffine outer = AncestorAffine(*parent);
    const InkingTransformSpec transform = parent->GetSubtreeTransform();
    if (transform.IsIdentity()) {
        return outer;
    }
    const float centerX = parent->GetAbsX()
                        + static_cast<float>(parent->GetWidth()) * 0.5f;
    const float centerY = parent->GetAbsY()
                        + static_cast<float>(parent->GetHeight()) * 0.5f;
    return InkingComposeAffine(
        outer, InkingAffineFromTransform(transform, centerX, centerY));
}

InkingAffine ClipChainAffine(const InkingWidget& node) noexcept {
    InkingAffine chain = AncestorAffine(node);
    const InkingTransformSpec transform = node.GetClipTransform();
    if (transform.IsIdentity()) {
        return chain;
    }
    const float centerX = node.GetAbsX()
                        + static_cast<float>(node.GetWidth()) * 0.5f;
    const float centerY = node.GetAbsY()
                        + static_cast<float>(node.GetHeight()) * 0.5f;
    return InkingComposeAffine(
        chain, InkingAffineFromTransform(transform, centerX, centerY));
}

InkingShapeBounds ClipBoundsInDevice(const InkingWidget& node,
                                     const InkingShapeBounds& localBounds) noexcept {
    if (localBounds.width <= 0.0f || localBounds.height <= 0.0f) {
        return InkingShapeBounds{0.0f, 0.0f, 0.0f, 0.0f};
    }

    const float scale = node.GetMagnification() > 0.0f
                            ? node.GetMagnification()
                            : 1.0f;
    InkingShapeBounds rect{(localBounds.x + node.GetAbsX()) * scale,
                           (localBounds.y + node.GetAbsY()) * scale,
                           localBounds.width * scale,
                           localBounds.height * scale};

    const InkingAffine chainRaw = ClipChainAffine(node);
    if (!chainRaw.IsIdentity()) {
        const InkingAffine chain{chainRaw.a, chainRaw.b, chainRaw.tx * scale,
                                 chainRaw.ty * scale};
        const InkingVec2 corners[4] = {
            InkingApplyAffine(chain, rect.x, rect.y),
            InkingApplyAffine(chain, rect.x + rect.width, rect.y),
            InkingApplyAffine(chain, rect.x, rect.y + rect.height),
            InkingApplyAffine(chain, rect.x + rect.width, rect.y + rect.height)};
        float minX = corners[0].x;
        float minY = corners[0].y;
        float maxX = corners[0].x;
        float maxY = corners[0].y;
        for (int i = 1; i < 4; ++i) {
            minX = corners[i].x < minX ? corners[i].x : minX;
            minY = corners[i].y < minY ? corners[i].y : minY;
            maxX = corners[i].x > maxX ? corners[i].x : maxX;
            maxY = corners[i].y > maxY ? corners[i].y : maxY;
        }
        rect = InkingShapeBounds{minX, minY, maxX - minX, maxY - minY};
    }
    return rect;
}

bool AncestorClipInDevice(const InkingWidget& node,
                          InkingShapeBounds& out) noexcept {
    bool has = false;
    InkingShapeBounds acc{};

    for (const InkingWidget* up = node.GetParent(); up != nullptr;
         up = up->GetParent()) {
        if (!up->HasSubtreeClip()) {
            continue;
        }
        const InkingShapeBounds rect =
            ClipBoundsInDevice(*up, up->GetSubtreeClipBounds());
        if (!has) {
            acc = rect;
            has = true;
            continue;
        }
        acc = IntersectBounds(acc, rect);
    }

    if (!has) {
        return false;
    }
    out = acc;
    return true;
}

}  // namespace inking_detail
