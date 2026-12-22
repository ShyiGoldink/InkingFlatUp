#pragma once

// 实现见 src/widget/InkingWidget.cpp。

#include <dataStruct/InkingAnchorData.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>
#include <drag/DragSpec.h>
#include <input/CursorShape.h>
#include <input/InkingKeyboardTarget.h>
#include <input/InkingPointerHandler.h>
#include <anchor/InkingAnchor.h>
#include <InkingConfig.h>

#include <memory>
#include <cstdint>
#include <vector>
#include <string>

struct SDL_Renderer;

// 前向声明
class InkingScene;
class InkingWidget;

namespace inking_detail {
// 顶点缓存槽
struct VertexCacheSlot;
// 统一的默认渲染：一块实心矩形，颜色取节点的 color。
void FillDefaultRect(const InkingWidget& node, float pixelX, float pixelY);
}

// 组件节点，在场景中以树的形式存在
class InkingWidget : public InkingAnchor {
public:
    // 虚析构 + 禁拷贝/移动：父子链与注册表不能出现指向同一对象的第二份关系
    ~InkingWidget() override;
    InkingWidget(const InkingWidget&) = delete;
    InkingWidget& operator=(const InkingWidget&) = delete;
    InkingWidget(InkingWidget&&) = delete;
    InkingWidget& operator=(InkingWidget&&) = delete;

    // 身份与场景归属
    // 回答外部自己是什么Tag
    Tag GetTag() const noexcept { return _tag; }
    // 沿父链向上寻找，直到找到Tag为Scene的场景，否则返回nullptr
    InkingScene* GetScene() const noexcept;

    // 树与所有权
    // 父节点
    InkingWidget* GetParent() const noexcept;
    // 直接子节点，本节点不负责子节点的生命周期
    const std::vector<InkingWidget*>& GetChildren() const noexcept;
    // 运行期挂子节点，传入的节点会作为本节点的子节点，会标脏重绘/命中烘培
    InkingWidget* AddChild(std::unique_ptr<InkingWidget> child);
    // 摘下一个由本节点拥有的子节点，把所有权交回调用方，不被绘制也不被命中，需要手动处理
    std::unique_ptr<InkingWidget> RemoveChild(InkingWidget* child);
    // 把本节点拥有的全部子节点摘下并销毁，并返回销毁了几个
    std::size_t ClearChildren() noexcept;
    // 本节点拥有几个子节点，是拥有的节点，不是全部的子节点。子节点分为拥有和借用
    std::size_t GetOwnedChildCount() const noexcept;
    // 改变本节点的父亲，表重绘脏和命中脏
    bool SetParent(InkingWidget* parent) noexcept;
    // 如果父亲的子节点没有自己，那么把自己挂上去
    void AttachToParentChildren() noexcept;
    // 查询父亲的子节点中没有有自己
    void DetachFromParentChildren() noexcept;

    // 几何与定位
    // 只读：设计宽度
    int GetWidth() const noexcept override;
    // 只读：设计高度
    int GetHeight() const noexcept override;
    // 相对于根的绝对横轴设计坐标，统一绘制、命中、包络、裁剪四处
    float GetAbsX() const noexcept;
    // 相对于根的绝对纵轴设计坐标，统一绘制、命中、包络、裁剪四处
    float GetAbsY() const noexcept;
    // 节点对整棵子树施加变换
    virtual InkingTransformSpec GetSubtreeTransform() const noexcept { return InkingTransformSpec{}; }
    // 改自身尺寸；某个方向传InkingResize::none表示该方向不动，负值忽略。
    bool Resize(int width, int height) noexcept;
    // 改自己的锚点
    bool ChangeSelfAnchor(const InkingAnchorPoint& anchor) noexcept;
    // 改追踪锚点
    bool ChangeTraceAnchor(const InkingAnchorPoint& anchor) noexcept;
    // 改位移
    bool ChangeOffset(float offsetX, float offsetY) noexcept;

    // 可见性与层级
    // 修改本节点自身的可见性，不递归修改子节点。可见性影响绘制、命中和交互状态，但不影响树结构。
    bool SetVisible(bool visible) noexcept;
    // 本节点在兄弟之间的层级
    int GetZIndex() const noexcept;
    // 兄弟之间层级相同时决定先后
    int GetRegisterOrder() const noexcept;
    // 改本节点在兄弟之间的层级，标重绘脏和命中脏
    bool ChangeZIndex(int zIndex) noexcept;
    // 返回a节点是否盖在b节点上
    static bool IsAbove(const InkingWidget& a, const InkingWidget& b) noexcept;

    // 渲染缩放
    // 设计单位向设备像素的倍率，包括窗口缩放和系统DPI，letterbox模式下，横轴/纵轴上倍率相同
    float GetDeviceWidth() const noexcept;
    // 设计单位向设备像素的倍率，包括窗口缩放和系统DPI，letterbox模式下，横轴/纵轴上倍率相同
    float GetDeviceHeight() const noexcept;
    // 窗口修改本节点的大小，不标脏
    void SetMagnification(float magnification) noexcept;

    // 帧推进
    // 每帧渲染，调用动画钩子
    void TickAnimation(float deltaSeconds) noexcept { onAnimationTick(deltaSeconds); }
    // 逻辑帧
    void LogicTick(float deltaSeconds) noexcept { onLogicTick(deltaSeconds); }

    // 标脏
    // 命中脏，上一次会影响命中的改动还没有被消费，在渲染之前消费
    bool IsDirty() const noexcept;
    // 清理命中脏，通常帧末统一消费
    void ClearDirty() noexcept;
    // 重绘脏，如果非脏的情况下，跳过一些不必要的重建绘制列表
    bool IsRepaintDirty() const noexcept;
    // 清理重绘脏，同样帧末统一消费
    void ClearRepaintDirty() noexcept;
    // 重绘脏要连续安静多少帧才算画面稳了
    static constexpr int kRepaintQuietFrames = 5;
    // 命中脏要连续安静多少帧
    static constexpr int kHitQuietFrames = 3;
    // 帧末统一消费里的一步：推进这个节点自己的安静帧计数，够数就清脏，避免多个组件每次标脏都重建
    void ConsumeDirtyFrame() noexcept;
    // 标命中脏，基类自动调用，子类无需调用
    void MarkHitDirty() noexcept;
    // 标重绘脏，基类自动调用，通常子类无需调用
    void MarkRepaintDirty() noexcept;
    // 标层级脏，需要场景参与重建层级和重建扁平绘制列表，通常子类无需调用；
    void MarkHierachyDirty() noexcept;

protected:
    // 构造函数，只给子类调用
    InkingWidget(InkingWidget* parent, const InkingAnchorData& data, Tag tag = Tag::Void);

    // 可重写钩子
    // 逻辑帧调用
    virtual void onLogicTick(float deltaSeconds);
    // 尺寸真的变了之后调用
    virtual void onSizeChanged();
    // 自身锚点真的变了之后调用
    virtual void onSelfAnchorChanged();
    // 追踪锚点真的变了之后调用
    virtual void onTraceAnchorChanged();
    // 偏移offstX和offsetY真的变了之后调用
    virtual void onOffsetChanged();
    // 兄弟间层级真的变了之后调用
    virtual void onZIndexChanged(int zIndex);
    // 父节点真的换了之后调用
    virtual void onParentChanged(InkingWidget* parent);
    // 本节点自己的可见性真的变了之后调用
    virtual void onVisibleChanged(bool visible);
    // 标记命中脏之后调用
    virtual void onHitDirty();
    // 节点动画
    virtual void onAnimationTick(float deltaSeconds);
    // 复合标脏，包括命中脏，重绘脏，结构脏
    void MarkStructureChanged() noexcept;
    // 尺寸为0时告警，不报错不崩溃，只是为了避免静默错误
    void WarnIfZeroSize(const char* moduleName) const;

    // 数据成员
    // 自己的标识是什么
    Tag _tag = Tag::Void;
    // 直接子节点，构造时登记，SetParent时搬家、析构时摘掉（非拥有）
    std::vector<InkingWidget*> _children;
    // 由本节点拥有的子节点
    std::vector<std::unique_ptr<InkingWidget>> _ownedChildren;
    // 兄弟间层级：同父下 z 越高画得越晚（越靠上）
    int _zIndex = 0;
    // 注册序号，构造时自动赋；只在 z 相同时决定先后
    int _registerOrder = 0;
    // 命中脏：会影响命中的改动还没被消费，
    bool _dirty = true;
    // 重绘脏：画面变了还没重绘（帧末消费）
    bool _repaintDirty = true;
    // 命中脏安静了多少帧，攒够数量后清除命中脏，新标脏会归零
    int _hitQuietFrames = 0;
    // 绘制脏安静了多少帧，攒够数量后清除绘制脏，新标脏会归零
    int _repaintQuietFrames = 0;
};
