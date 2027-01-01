#include <image/InkingImage.h>

#include "InkingImageCommon.h"

InkingImage::InkingImage(InkingWidget* parent, const InkingImageData& data)
    : InkingComponent(parent, data), _data(data) {}

bool InkingImage::SetAssetId(std::uint32_t assetId) noexcept {
    return InkingImageSetAssetId(*this, _data, assetId);
}

bool InkingImage::SetFit(InkingImageFit fit) noexcept {
    return InkingImageSetFit(*this, _data, fit);
}

bool InkingImage::HitTest(float worldX, float worldY) const {
    return InkingImageHitContains(*this, InkingShapeSpec::Rect(), worldX,
                                  worldY);
}

void InkingImage::onRender(float pixelX, float pixelY) const {
    InkingPaintImageBody(*this, InkingShapeSpec::Rect(), _data, pixelX, pixelY);
}
