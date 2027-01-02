#pragma once

#include <ability/hit/InkingClickAble.h>
#include <ability/state/InkingThreeStateAble.h>
#include <dataStruct/InkingButtonData.h>
#include <dataStruct/InkingTextData.h>
#include <event/InkingEvent.h>
#include <image/InkingImage.h>

#include <cstdint>
#include <string>

// 预制件：按钮（三态状态入口 + 默认外观 + 底色/图片 + 居中单行文字 + 点击）
//
// 开箱可用：构造后按当前主题的三态默认色显示（见 InkingButtonData），指针进出由
// InkingThreeStateAble 维护状态。要自定义外观（改底色/文字/字体色、Resize、换图…）
// 请基于派生类，重写 onStateNormal / onStateHover / onStatePressed 三个状态钩子。
class InkingButton : public InkingImage, public InkingClickAble, public InkingThreeStateAble {
public:
    InkingButton(InkingWidget* parent, const InkingButtonData& data);
    InkingButton(InkingWidget* parent, std::string text);

    const InkingButtonData& GetData() const noexcept { return _buttonData; }
    std::uint32_t GetAssetId() const noexcept { return _buttonData.assetId; }
    InkingImageFit GetFit() const noexcept { return _buttonData.fit; }
    const InkingShapeSpec& GetShape() const noexcept override { return _buttonData.shape; }
    const std::string& GetText() const noexcept { return _buttonData.text; }

    // 换文字：清洗为单行，变了标重绘脏
    bool SetText(std::string text) noexcept;
    // 换文字颜色：0 = 跟随主题三态文字色，非 0 固定
    bool SetTextColor(std::uint32_t color) noexcept;
    // 换底色：0 = 跟随主题三态底色，非 0 固定
    bool SetColor(std::uint32_t color) noexcept;
    bool SetFontSize(float fontSize) noexcept;
    bool SetFontAssetId(std::uint32_t fontAssetId) noexcept;
    // 换底图与适配：assetId 为 0 清图，未注册或读失败保留旧图
    bool SetImage(std::uint32_t assetId, InkingImageFit fit) noexcept;
    bool SetAssetId(std::uint32_t assetId) noexcept;
    bool SetFit(InkingImageFit fit) noexcept;
    // 换形状：标重绘脏与命中脏
    bool SetShape(const InkingShapeSpec& shape) noexcept;

    // 点击事件槽；一次点击先发它，再调 onClicked
    InkingEvent<> clickedEvent;
    // 设或清点击回调，重复设置替换上一个
    void SetClicked(InkingEvent<>::Handler handler);

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override { return _buttonData.layoutItemMode; }

    InkingShapeBounds GetHitEnvelope() const override;
    bool HitTest(float worldX, float worldY) const override;
    InkingCursorShape GetCursorShape() const noexcept override;
    bool Activate() override;

protected:
    // 钩子：一次完整点击（按下与抬起都落在本组件内）
    virtual void onClicked();

    // 状态钩子 onStateNormal / onStateHover / onStatePressed 来自 InkingThreeStateAble，
    // 基类默认空实现；派生类在这里写自己的外观切换，离开时由 onStateNormal 复位自己的字段。

    void onRender(float pixelX, float pixelY) const override;
    void onPointerHover(bool hover) override;
    void onPointerPress(InkingPointerButton button, bool press) override;
    void onPointerClick(InkingPointerButton button, float designX, float designY) override;

    // 内部过渡：进出三态时拍/清滞回快照并标重绘脏（final，业务请用三态钩子）
    void onStateTransition() noexcept final;

private:
    // 当前状态应使用的底色 / 文字色（字段为 0 时按主题取）
    std::uint32_t ResolveColor() const noexcept;
    std::uint32_t ResolveTextColor() const noexcept;
    // 命中判定的几何：悬停/按下且有快照时用快照，否则用当前几何
    void ActiveHitGeometry(InkingShapeSpec& shape, int& width, int& height) const noexcept;

    InkingButtonData _buttonData;
    InkingEvent<>::Token _clickedToken = 0;
    // 滞回快照：进入悬停/按下时拍下的几何，回普通态清空
    bool _hoverGeometryValid = false;
    InkingShapeSpec _hoverShape = InkingShapeSpec::Rect();
    int _hoverWidth = 0;
    int _hoverHeight = 0;
    mutable InkingTextMeasureCache _measureCache;
};
