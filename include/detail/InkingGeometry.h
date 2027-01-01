#pragma once

/*
几何辅助：祖先子树变换与设备像素裁剪换算
*/

#include <dataStruct/InkingAffine.h>
#include <dataStruct/InkingShapeSpec.h>

class InkingWidget;

namespace inking_detail {

//从根到 node 的祖先子树变换复合
InkingAffine AncestorAffine(const InkingWidget& node) noexcept;
//裁剪链仿射：祖先变换加节点自己的裁剪变换
InkingAffine ClipChainAffine(const InkingWidget& node) noexcept;
//本地裁剪矩形换算到设备像素
InkingShapeBounds ClipBoundsInDevice(const InkingWidget& node,
                                     const InkingShapeBounds& localBounds) noexcept;
//所有祖先裁剪的交集，没有祖先裁剪时返回 false
bool AncestorClipInDevice(const InkingWidget& node, InkingShapeBounds& out) noexcept;

//两个矩形的交集，某一维不重叠时该维夹到 0
inline InkingShapeBounds IntersectBounds(const InkingShapeBounds& a,
                                         const InkingShapeBounds& b) noexcept {
    const float minX = a.x > b.x ? a.x : b.x;
    const float minY = a.y > b.y ? a.y : b.y;
    const float aMaxX = a.x + a.width;
    const float bMaxX = b.x + b.width;
    const float aMaxY = a.y + a.height;
    const float bMaxY = b.y + b.height;
    const float maxX = aMaxX < bMaxX ? aMaxX : bMaxX;
    const float maxY = aMaxY < bMaxY ? aMaxY : bMaxY;
    const float w = maxX - minX;
    const float h = maxY - minY;
    return InkingShapeBounds{minX, minY, w > 0.0f ? w : 0.0f, h > 0.0f ? h : 0.0f};
}

}  // namespace inking_detail
