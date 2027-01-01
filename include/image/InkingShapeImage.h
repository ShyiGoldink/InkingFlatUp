#pragma once

#include <ability/hit/InkingShapeAble.h>
#include <component/InkingComponent.h>
#include <image/InkingImageData.h>

//任意形状图片组件：在矩形图片之上叠加一份形状，绘制、命中、包围盒共用同一份形状
//
//与 InkingImage 的差别只有形状：onRender 按 shape 裁剪贴图（SDF 形状网格），
//命中用形状 SDF 精确判定（不是整框），命中索引用形状的 AABB 做保守包络
class InkingShapeImage : public InkingComponent, public InkingShapeAble {
public:
    InkingShapeImage(InkingWidget* parent, const InkingShapeImageData& data);

    const InkingShapeImageData& GetData() const noexcept { return _data; }
    //形状能力：返回 _data.shape 的引用；引用必须稳定，所以形状住在数据成员里
    const InkingShapeSpec& GetShape() const noexcept override {
        return _data.shape;
    }

    //换图 / 换适配模式：与 InkingImage 同一口径（失败保留旧值，相等早退）
    bool SetAssetId(std::uint32_t assetId) noexcept;
    bool SetFit(InkingImageFit fit) noexcept;
    std::uint32_t GetAssetId() const noexcept { return _data.assetId; }
    InkingImageFit GetFit() const noexcept { return _data.fit; }
    //换形状：相等返回 false；否则标重绘脏 + 命中脏（形状变了包络跟着变）
    bool SetShape(const InkingShapeSpec& shape) noexcept;

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override {
        return _data.layoutItemMode;
    }
    //指针落在形状内才算命中（InkingShapeContains，全形状 SDF）
    bool HitTest(float worldX, float worldY) const override;
    //命中索引用的保守包络：形状的 AABB（InkingGetShapeBounds）
    InkingShapeBounds GetHitEnvelope() const override;

protected:
    void onRender(float pixelX, float pixelY) const override;

private:
    InkingShapeImageData _data;
};
