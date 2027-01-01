#include <image/InkingShapeImage.h>

#include "InkingImageCommon.h"

InkingShapeImage::InkingShapeImage(InkingWidget* parent,
                                   const InkingShapeImageData& data)
    : InkingComponent(parent, data), _data(data) {}

bool InkingShapeImage::SetAssetId(std::uint32_t assetId) noexcept {
    return InkingImageSetAssetId(*this, _data, assetId);
}

bool InkingShapeImage::SetFit(InkingImageFit fit) noexcept {
    return InkingImageSetFit(*this, _data, fit);
}

bool InkingShapeImage::SetShape(const InkingShapeSpec& shape) noexcept {
    if (InkingShapeSpecEqual(shape, _data.shape)) {
        return false;
    }
    _data.shape = shape;
    //形状变了：画面要重画，命中包络也跟着变，两个脏都要标
    MarkRepaintDirty();
    MarkHitDirty();
    return true;
}

bool InkingShapeImage::HitTest(float worldX, float worldY) const {
    return InkingImageHitContains(*this, _data.shape, worldX, worldY);
}

InkingShapeBounds InkingShapeImage::GetHitEnvelope() const {
    return InkingGetShapeBounds(_data.shape, GetWidth(), GetHeight());
}

void InkingShapeImage::onRender(float pixelX, float pixelY) const {
    InkingPaintImageBody(*this, _data.shape, _data, pixelX, pixelY);
}
