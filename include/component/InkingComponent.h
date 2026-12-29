#pragma once

#include <widget/InkingWidget.h>

class InkingComponent : public InkingWidget, public InkingPointerHandler, public InkingKeyboardTarget {
public:
    // 析构在 cpp 定义：VertexCacheSlot 完整定义只在 cpp 可见
    ~InkingComponent() override;

    virtual bool HasLayoutAnimation() const noexcept { return false; }
    bool OwnsSubtreeHit() const noexcept override { return false; }

    bool HitTest(float worldX, float worldY) const override;
    InkingCursorShape GetCursorShape() const noexcept override;
    virtual bool Activate() { return false; }
    virtual InkingShapeBounds GetHitEnvelope() const;
    void SetHitPassThrough(bool passThrough) noexcept;
    bool IsHitPassThrough() const noexcept override;

    InkingShapeBounds GetSubtreeClipBounds() const noexcept override;
    InkingTransformSpec GetClipTransform() const noexcept override;

    // 前往场景申请成为当前唯一焦点
    void SetSingleFocus();

    // 在运行期设置变换，返回是否成功修改。需要AcceptsExternalTransform()同意
    bool SetDisplayTransform(const InkingTransformSpec& transform) noexcept;
    // 清掉外部显示变换，回归组件自己的变换规则，成功清除后标重绘脏和命中脏
    bool ClearDisplayTransform() noexcept;
    // 返回当前的外部显示变换，没有设置外部变换时，返回默认单位
    const InkingTransformSpec& GetExternalTransform() const noexcept;
    // 计算工具函数，将自身变换与外部变换按照数学方法计算合并
    InkingTransformSpec CombineWithExternal(const InkingTransformSpec& own) const noexcept;
    // 返回本节点是否允许外部显示变换，默认false=不接受
    virtual bool AcceptsExternalTransform() const noexcept;
    // 返回外部显示变换确实改过的次数。自检的计数观测口。
    std::uint64_t GetDisplayTransformRevision() const noexcept;
    // 返回外部显示变换被拒绝了几次
    std::uint64_t GetDisplayTransformRejectedCount() const noexcept;

    // 本节点的占位填充色，0xAARRGGBB。颜色不标命中脏。
    std::uint32_t GetColor() const noexcept;
    // 场景使用，将节点交给渲染器去渲染
    void SubmitToRenderer(SDL_Renderer* renderer, float absX, float absY) const override;
    // 将节点的装饰笔提交给渲染器
    void SubmitDecorationToRenderer(SDL_Renderer* renderer, float absX, float absY) const override;

protected:
    // 构造函数，只给子类调用
    InkingComponent(InkingWidget* parent, const InkingAnchorData& data);

    // 本节点渲染
    virtual void onRender(float pixelX, float pixelY) const;
    // 本节点装饰笔绘制
    virtual void onRenderDecoration(float pixelX, float pixelY) const;

    // 本节点的顶点缓存槽，静止帧直接复用顶点
    mutable std::unique_ptr<inking_detail::VertexCacheSlot> _vertexCache;

    // 运行期外部显示变换
    InkingTransformSpec _displayTransform{};
    // 外部变换真的改过几次
    std::uint64_t _displayTransformRevision = 0;
    // 因为组件没声明支持而被拒了几次
    std::uint64_t _displayTransformRejected = 0;

    // 命中后让不让过（三态里的 PassThrough）。默认 Block。
    bool _hitPassThrough = false;
    // 占位填充色 0xAARRGGBB
    std::uint32_t _color = 0xFF569CD6u;

private:
    // 搭建渲染上下文，返回设计坐标到设备像素的倍率
    float BeginRenderSlots(SDL_Renderer* renderer) const;
    // 拆除渲染上下文
    void EndRenderSlots() const;
};
