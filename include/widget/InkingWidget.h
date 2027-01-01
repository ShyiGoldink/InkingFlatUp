#pragma once

// 实现见 src/widget/InkingWidget.cpp。

#include <dataStruct/InkingAnchorData.h>
#include <dataStruct/InkingLayout.h>
#include <dataStruct/InkingShapeSpec.h>
#include <dataStruct/InkingTransform.h>
#include <event/InkingEvent.h>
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

class InkingScene;
class InkingWidget;
class InkingLayout;

namespace inking_detail {
// 顶点缓存槽，此处仅前置声明
struct VertexCacheSlot;
// 统一的默认渲染：一块实心矩形，颜色取节点的 color。
void FillDefaultRect(const InkingWidget& node, float pixelX, float pixelY);
}

// 沿父链向上冒泡的树通知类型
enum class InkingTreeBubble : std::uint8_t {
    HierarchyDirty = 0, // 结构脏冒泡
    Detach,             // 节点摘除/析构/换父通知（在改 _parent 前发）
    SingleFocusRequest, // 组件申请成为当前唯一焦点
};

// 组件节点，在场景中以树的形式存在
class InkingWidget : public InkingAnchor {
public:
    // 布局脏事件：参数 1 为来源节点（结构冒泡时来源可能正在析构，监听者不得解引用！），
    // 参数 2 为 true 表示尺寸变化、false 表示结构/可见性/摘除变化。
    // 约定：监听者（如 InkingLayout）在回调里只标脏、不立即求解，等帧前统一 flush。
    InkingEvent<InkingWidget*, bool> layoutDirtyEvent;

    // 虚析构 + 禁拷贝/移动：父子链与注册表不能出现指向同一对象的第二份关系
    ~InkingWidget() override;
    InkingWidget(const InkingWidget&) = delete;
    InkingWidget& operator=(const InkingWidget&) = delete;
    InkingWidget(InkingWidget&&) = delete;
    InkingWidget& operator=(InkingWidget&&) = delete;

    // 回答外部自己是什么Tag
    Tag GetTag() const noexcept { return _tag; }
    // 沿父链向上寻找所属场景，没有场景时返回 nullptr
    virtual InkingScene* GetScene() const noexcept;

    // 父节点
    InkingWidget* GetParent() const noexcept;
    // 直接子节点，按挂接顺序排列。子节点的生命周期不一定由本节点负责。
    const std::vector<InkingWidget*>& GetChildren() const noexcept;
    // 把 child 挂成本节点的子节点，不接管 child 的生命周期。child 为空、或挂上去父链会成环时返回 nullptr。
    InkingWidget* AddChild(InkingWidget* child);
    // 改变本节点的父亲，标结构脏、重绘脏与命中脏。成环时拒绝。
    bool SetParent(InkingWidget* parent) noexcept;

    // 接管 child 的生命周期；入参基于右值引用成功才move，被拒绝时 child 仍归调用方
    InkingWidget* OwnChild(std::unique_ptr<InkingWidget>&& child);
    // 交回 child 的所有权；child 仍然挂在原来的树上、仍然被绘制与命中
    std::unique_ptr<InkingWidget> ReleaseOwnedChild(InkingWidget* child);
    // 销毁本节点拥有的全部节点，返回销毁了几个；被销毁的节点会自己从树上摘掉。
    std::size_t ClearOwnedChildren() noexcept;
    // 本节点拥有几个节点。这是拥有的节点数，不是子节点数。
    std::size_t GetOwnedChildCount() const noexcept;
    // 谁拥有本节点，没有拥有者时返回 nullptr。
    InkingWidget* GetOwner() const noexcept;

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

    // 判断设计坐标点是否命中本节点自身，基类默认不命中
    virtual bool HitTest(float, float) const { return false; }
    // 命中测试：递归向下找最上层且不让过的子节点，没有再问自身，基类统一走全类型子节点
    virtual InkingWidget* HitTestNode(float worldX, float worldY) noexcept;
    // 是否由本容器统一负责整棵子树的命中（true 时子节点不单独进入外层命中扫描）
    virtual bool OwnsSubtreeHit() const noexcept { return false; }
    // 是否把超出裁剪区的子孙绘制/命中裁掉（默认由 _subtreeClip 决定，false）
    virtual bool HasSubtreeClip() const noexcept { return _subtreeClip; }
    // 开关子树裁剪；变化时标命中脏与重绘脏（InkingLayout 默认给拥有者打开）
    void SetSubtreeClip(bool enabled) noexcept;
    // 挂在拥有者上的布局对象（没有为 nullptr；由 InkingLayout 构造/析构自动登记与摘除）
    InkingLayout* GetLayout() const noexcept { return _layout; }
    // 被排列者选项：默认“不改变大小”（保守），子类可重写为读自己的 Data
    virtual InkingLayoutItemMode GetLayoutItemMode() const noexcept { return InkingLayoutItemMode::Unchanged; }
    // 裁剪区矩形（相对本节点左上角的设计坐标），默认是自身整块矩形
    virtual InkingShapeBounds GetSubtreeClipBounds() const noexcept { return InkingShapeBounds{0.0f, 0.0f, static_cast<float>(_width), static_cast<float>(_height)}; }
    // 裁剪区跟随的变换，默认取本节点对子树的变换
    virtual InkingTransformSpec GetClipTransform() const noexcept { return GetSubtreeTransform(); }
    // 命中后是否让过给下层，基类默认 false 即 Block 不让过
    virtual bool IsHitPassThrough() const noexcept { return false; }
    // 指针停在本节点上时的系统光标形状，默认 Default
    virtual InkingCursorShape GetCursorShape() const noexcept { return InkingCursorShape::Default; }
    // 是否进入场景的逻辑帧紧凑名单，只在重建逻辑名单时读
    bool WantsLogicTick() const noexcept { return _wantsLogicTick; }
    // 是否接受成为域焦点
    bool AcceptsBroadFocus() const noexcept { return _acceptsBroadFocus; }
    // 是否接收指针滚轮，供场景滚轮降级链查询
    virtual bool WantsPointerWheel() const noexcept { return false; }
    // 本帧是否有装饰笔要绘制，没有则场景跳过装饰笔排队
    virtual bool HasRenderDecoration() const noexcept { return false; }
    // 把本节点交给渲染器绘制，基类默认空实现
    virtual void SubmitToRenderer(SDL_Renderer*, float, float) const {}
    // 把本节点的装饰笔交给渲染器绘制，基类默认空实现
    virtual void SubmitDecorationToRenderer(SDL_Renderer*, float, float) const {}

    // 设计单位向设备像素的横向倍率，包括窗口缩放和系统DPI
    float GetDeviceWidth() const noexcept;
    // 设计单位向设备像素的纵向倍率，包括窗口缩放和系统DPI
    float GetDeviceHeight() const noexcept;
    // 窗口修改本节点的大小，不标脏
    void SetMagnification(float magnification) noexcept;

    // 每帧渲染，调用动画钩子
    void TickAnimation(float deltaSeconds) noexcept { onAnimationTick(deltaSeconds); }
    // 逻辑帧
    void LogicTick(float deltaSeconds) noexcept { onLogicTick(deltaSeconds); }

    // 查询命中脏（未来空间索引的预留插座）
    bool IsHitDirty() const noexcept;
    // 显式清理命中脏标志
    void ClearHitDirty() noexcept;
    // 查询重绘脏
    bool IsRepaintDirty() const noexcept;
    // 清理重绘脏并归零安静帧计数
    void ClearRepaintDirty() noexcept;
    // 重绘脏要连续安静多少帧才算画面稳了
    static constexpr int kRepaintQuietFrames = 5;
    // 帧末消费一步：只推进重绘脏安静帧计数，绝不清命中脏
    void ConsumeDirtyFrame() noexcept;
    // 标命中脏并调 onHitDirty
    void MarkHitDirty() noexcept;
    // 标重绘脏并归零安静帧计数
    void MarkRepaintDirty() noexcept;
    // 标结构脏（非虚），通过 onTreeBubble 冒泡给所属场景
    void MarkHierarchyDirty() noexcept;

protected:
    // 构造函数，只给子类调用
    InkingWidget(InkingWidget* parent, const InkingAnchorData& data, Tag tag = Tag::Void);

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
    // 树通知冒泡钩子：基类默认沿父链往上转发，InkingScene 接住处理
    virtual void onTreeBubble(InkingTreeBubble type, InkingWidget* source) noexcept;
    // 节点动画
    virtual void onAnimationTick(float deltaSeconds);
    // 复合标脏，包括命中脏，重绘脏，结构脏
    void MarkStructureChanged() noexcept;
    // 尺寸为0时告警，不报错不崩溃，只是为了避免静默错误
    void WarnIfZeroSize(const char* moduleName) const;

    // 如果父亲的子节点里还没有自己，把自己挂上去
    void AttachToParentChildren() noexcept;
    // 如果父亲的子节点里有自己，把自己摘下来
    void DetachFromParentChildren() noexcept;
    // 拥有者通知：node 即将析构，把它从本节点的拥有表里摘掉（不销毁、不动树）
    void ForgetOwnedNode(InkingWidget* node) noexcept;

    // 自己的标识是什么
    Tag _tag = Tag::Void;
    // 直接子节点（树），构造时登记、SetParent时搬家、析构时摘掉；不一定由本节点拥有
    std::vector<InkingWidget*> _children;
    // 由本节点拥有的节点（所有权），与 _children 互不蕴含
    std::vector<std::unique_ptr<InkingWidget>> _ownedChildren;
    // 拥有本节点的节点，没有拥有者时为 nullptr；析构时据此从拥有者表里摘掉
    InkingWidget* _owner = nullptr;
    // 兄弟间层级：同父下 z 越高画得越晚（越靠上）
    int _zIndex = 0;
    // 注册序号，构造时自动赋；只在 z 相同时决定先后
    int _registerOrder = 0;

    // 命中脏：预留插座，写入口标它、只有 ClearHitDirty 显式清它
    bool _hitDirty = true;
    // 重绘脏：画面变了还没重绘（帧末消费）
    bool _repaintDirty = true;
    // 结构脏：结构改变需要重建，只有InkingScene消费
    bool _hierarchyDirty = true;
    // 绘制脏安静了多少帧，攒够数量后清除绘制脏，新标脏会归零
    int _repaintQuietFrames = 0;
    //是否想要逻辑帧的内容
    bool _wantsLogicTick = false;
    //是否接受成为域焦点
    bool _acceptsBroadFocus = false;
    //子树裁剪开关（HasSubtreeClip 默认读它；Grid 溢出/2px 溢出不可见依赖它）
    bool _subtreeClip = false;
    //本节点持有的 InkingLayout（非拥有指针，由 InkingLayout 构造/析构维护）
    InkingLayout* _layout = nullptr;

    friend class InkingLayout;
};
