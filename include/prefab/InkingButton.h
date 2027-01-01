#pragma once

#include <ability/hit/InkingClickAble.h>
#include <ability/state/InkingThreeStateAble.h>
#include <dataStruct/InkingButtonData.h>
#include <dataStruct/InkingTextData.h>
#include <event/InkingEvent.h>
#include <image/InkingImage.h>

#include <cstdint>
#include <string>

// 预制件：带三态外观、底色（纯色或图片）、居中单行文字与点击能力的按钮
class InkingButton : public InkingImage, public InkingClickAble, public InkingThreeStateAble {
public:
    InkingButton(InkingWidget* parent, const InkingButtonData& data);
    InkingButton(InkingWidget* parent, std::string text);

    const InkingButtonData& GetData() const noexcept { return _buttonData; }
    std::uint32_t GetAssetId() const noexcept { return _buttonData.assetId; }
    InkingImageFit GetFit() const noexcept { return _buttonData.fit; }
    const InkingShapeSpec& GetShape() const noexcept override { return _buttonData.shape; }
    const std::string& GetText() const noexcept { return _buttonData.text; }
    bool IsTransitioning() const noexcept { return _transitioning; }

    // 换文字：清洗为单行，变了标重绘脏
    bool SetText(std::string text) noexcept;
    bool SetTextColor(std::uint32_t color) noexcept;
    bool SetFontSize(float fontSize) noexcept;
    bool SetFontAssetId(std::uint32_t fontAssetId) noexcept;
    // 换底图与适配：assetId 为 0 清图，未注册或读失败保留旧图
    bool SetImage(std::uint32_t assetId, InkingImageFit fit) noexcept;
    bool SetAssetId(std::uint32_t assetId) noexcept;
    bool SetFit(InkingImageFit fit) noexcept;
    // 换形状：标重绘脏与命中脏
    bool SetShape(const InkingShapeSpec& shape) noexcept;
    // 换三态配置：从当前显示值走向当前状态的新目标
    bool SetThreeState(const InkingButtonThreeState& threeState) noexcept;

    // 点击事件槽；一次点击先发它，再调 onClicked
    InkingEvent<> clickedEvent;
    // 设或清点击回调，重复设置替换上一个
    void SetClicked(InkingEvent<>::Handler handler);

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override { return _buttonData.layoutItemMode; }

    InkingShapeBounds GetHitEnvelope() const override;
    bool HitTest(float worldX, float worldY) const override;
    InkingCursorShape GetCursorShape() const noexcept override;
    bool Activate() override;

    bool SetHovered(bool hovered) noexcept override;
    bool SetPressed(bool pressed) noexcept override;
    InkingThreeState GetState() const noexcept override;
    std::uint32_t GetDisplayColor() const noexcept override;
    const InkingTransformSpec& GetDisplayTransform() const noexcept override;
    InkingVec2 GetDisplaySize() const noexcept override;
    bool Advance(float deltaSeconds) noexcept override;

protected:
    virtual void onClicked();

    void onRender(float pixelX, float pixelY) const override;
    void onAnimationTick(float deltaSeconds) override;
    void onSizeChanged() override;
    void onPointerHover(bool hover) override;
    void onPointerPress(InkingPointerButton button, bool press) override;
    void onPointerClick(InkingPointerButton button, float designX, float designY) override;

private:
    const InkingButtonStateStyle& StyleFor(InkingThreeState state) const noexcept;
    std::uint32_t TargetColor(InkingThreeState state) const noexcept;
    float TargetWidth(InkingThreeState state) const noexcept;
    float TargetHeight(InkingThreeState state) const noexcept;
    void StateGeometry(InkingThreeState state, int& width, int& height,
                       InkingTransformSpec& transform) const noexcept;
    bool UpdateStateFromInput() noexcept;
    bool ApplyCurrentTarget() noexcept;
    int DisplayWidthInt() const noexcept;
    int DisplayHeightInt() const noexcept;

    InkingButtonData _buttonData;
    InkingEvent<>::Token _clickedToken = 0;
    bool _hovered = false;
    bool _pressed = false;
    InkingThreeState _state = InkingThreeState::Normal;
    std::uint32_t _displayColor = 0;
    InkingTransformSpec _displayTransform{};
    float _displayWidth = 0.0f;
    float _displayHeight = 0.0f;
    bool _transitioning = false;
    float _transitionElapsed = 0.0f;
    float _transitionDuration = 0.0f;
    std::uint32_t _fromColor = 0;
    InkingTransformSpec _fromTransform{};
    float _fromWidth = 0.0f;
    float _fromHeight = 0.0f;
    mutable InkingTextMeasureCache _measureCache;
};
