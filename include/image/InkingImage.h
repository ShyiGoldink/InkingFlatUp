#pragma once

#include <component/InkingComponent.h>
#include <image/InkingImageData.h>

#include <cstdint>

//矩形图片组件：assetId 指向的位图按 fit 画进组件矩形
//
//命中语义与 InkingText 相反：图片是画面上的实体，指针落在组件矩形内就算命中它
//（不穿透；整张设计稿当背景要穿透时，用基类的 SetHitPassThrough 显式打开）
//画不出图（assetId 未注册 / 解码失败）时退回按占位色填充，不把画面变成洞
class InkingImage : public InkingComponent {
public:
    InkingImage(InkingWidget* parent, const InkingImageData& data);

    const InkingImageData& GetData() const noexcept { return _data; }
    std::uint32_t GetAssetId() const noexcept { return _data.assetId; }
    InkingImageFit GetFit() const noexcept { return _data.fit; }

    //运行期换图：相等返回 false；0 = 清图退回纯色；未注册/读取失败保留旧图返回 false
    bool SetAssetId(std::uint32_t assetId) noexcept;
    //换适配模式：相等返回 false
    bool SetFit(InkingImageFit fit) noexcept;

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override {
        return _data.layoutItemMode;
    }
    //图片是实体：落在组件矩形内就算命中（InkingComponent 基类的桩恒 false）
    bool HitTest(float worldX, float worldY) const override;

protected:
    void onRender(float pixelX, float pixelY) const override;

private:
    InkingImageData _data;
};
