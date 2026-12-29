#pragma once

#include <functional>
#include <optional>
#include <atomic>

#include <scene/SceneRegisterToken.h>
#include <scene/InkingSceneLibrary.h>
#include <scene/InkingHitResult.h>
#include <widget/InkingWidget.h>

#include <input/KeyboardInput.h>
#include <input/PointerButton.h>
#include <input/MouseInput.h>

class InkingComponent;
struct SDL_Renderer;
class InkingField;

class InkingScene : public InkingWidget {
public:
    InkingScene(InkingWidget* parent, const InkingAnchorData& data);
    ~InkingScene() override;

    InkingScene(const InkingScene&) = delete;
    InkingScene& operator=(const InkingScene&) = delete;
    InkingScene(InkingScene&&) = delete;
    InkingScene& operator=(InkingScene&&) = delete;

    //场景名。子类在实现时必须提供。
    virtual const std::string& GetSceneName() const noexcept = 0;
    InkingScene* GetScene() const noexcept override;
    //查询这个场景当前是否登记在场景库里
    bool IsRegistered() const noexcept;
    //查询注册是否被库驳回
    bool IsRejected() const noexcept;
    //查询场景是否被库关掉过
    bool IsClosed() const noexcept;

    //逻辑帧
    void TickLogic(double fixedStepSeconds);
    //渲染帧
    void TickFrame(double deltaSeconds);

    //动画订阅编号，用于查询动画订阅在数据中的储存
    using AnimationSubscribeId = std::uint64_t;
    //动画的回调函数
    using AnimationCallback = std::function<void(double stepSeconds)>;
    //获取当前动画时间线上的时间
    double AnimationSeconds() const noexcept;
    //订阅动画，返回订阅编号
    AnimationSubscribeId SubscribeAnimation(double intervalSeconds,AnimationCallback callback);
    //退订动画
    bool UnsubscribeAnimation(AnimationSubscribeId Id);
    //当前有多少个活着的动画订阅。自检用
    std::size_t AnimationSubscriberCount() const noexcept;
    //返回补帧时追不上的次数，即由于要补的帧太多，导致无法补完的次数
    std::uint64_t GetAnimationCatchUpDropCount() const noexcept;

    //更新绘制列表
    const std::vector<InkingWidget*>& BuildDrawList() noexcept;
    //当前绘制列表里有多少项，自检用
    std::size_t GetDrawItemCount() noexcept;
    //强制重建绘制列表，返回重建后列表里有多少项
    std::size_t RebuildRenderList();

    InkingHitResult QueryHit(float designX, float designY) noexcept;
    std::uint64_t GetStructureGeneration() const noexcept;
    std::size_t GetLogicTickNodeCount() const noexcept;
    std::uint64_t GetLogicNodesRebuildCount() const noexcept;

    //帧末消费，消费重绘脏和指针脏
    void ConsumeFrameDirty() noexcept;
    //本帧还有多少重绘脏等待消费
    int GetRepaintingNodeCount() const noexcept;
    // 当前挂着预留命中脏标志的节点数，仅供诊断不清脏
    int GetHitDirtyNodeCount() const noexcept;
    //返回是否有指针脏
    bool IsPointerDirty() const noexcept;

    //基于设计坐标和指针状态将设置指针在屏幕上的位置
    void SetPointerState(float designX, float designY,const InkingPointerDownState& down, bool inside,InkingPointerSource source) noexcept;
    //快捷写法，基于设计坐标，指针状态确定为左键按下
    void SetPointerState(float designX, float designY, bool primaryDown,bool inside) noexcept {
        SetPointerState(designX, designY,InkingPointerDownState{primaryDown, false}, inside,InkingPointerSource::Mouse);
    }
    //获取指针的滚轮增量
    void SetPointerWheel(float deltaX, float deltaY) noexcept;
    void DispatchPointer();
    //指针的 x，设计坐标。
    float GetPointerX() const noexcept;
    //指针的 y，设计坐标。
    float GetPointerY() const noexcept;
    //主键是否按着
    bool IsPointerDown() const noexcept;
    //次键是否按着
    bool IsSecondaryPointerDown() const noexcept;
    //主键和次键的按下状态整包
    const InkingPointerDownState& GetPointerDown() const noexcept;
    //按下的坐标点
    InkingMousePoint GetPressOrigin(InkingPointerButton button) const noexcept;
    //返回指针在不在窗口里
    bool IsPointerInside() const noexcept;
    //返回本帧内指针的向上增量
    float GetPointerWheelX() const noexcept;
    //返回本帧内指针的向下增量
    float GetPointerWheelY() const noexcept;
    //返回主键按着哪个节点
    InkingWidget* GetPressedNode() const noexcept;
    //返回次键按着哪个节点
    InkingWidget* GetSecondaryPressedNode() const noexcept;

    //获取键盘的输入
    void SetKeyboardInput(const InkingKeyboardInput& input) noexcept;
    //当前键盘状态，便于组件轮询
    const InkingKeyboardState& GetKeyboardState() const noexcept;
    //键盘事件提供给焦点
    void DispatchKeyboard();

    //预加载状态
    enum class PreloadState : std::uint8_t {
        Idle = 0,
        Queued,
        Done,
        Failed,
    };
    //要求预加载
    bool RequestPreload();
    //当前预加载状态
    PreloadState GetPreloadState() const noexcept;
    //预加载是否跑完并成功
    bool IsPreloaded() const noexcept;
    //预加载是否跑完但失败
    bool IsPreloadFailed() const noexcept;
    //预加载是否跑完
    bool IsPreloadFinished() const noexcept;
    //假设场景有预加载，查询是否结束
    bool HasUndeliveredPreloadFinish() const noexcept {return IsPreloadFinished() && !_preloadFinishedNotified;}
    //查询场景是否正在被渲染
    bool IsActive() const noexcept;
    //被库关闭时调用的通知，只是不渲染，未销毁
    void MarkClosed() noexcept;
    //被库调整为活跃状态进行渲染的通知
    void SetActiveFromLibrary(bool active) noexcept;
    //直接在UI线程进行预加载，因为如果直接show的话，要求预加载必须完成
    bool PreloadNow();
    //预加载结束之后在UI线程进行消费
    bool ConsumePreloadFinish() noexcept;

    // 焦点关系处理
    InkingWidget* GetSingleFocus() const noexcept { return _singleFocus; }
    InkingWidget* GetBroadFocus() const noexcept { return _broadFocus; }

    //声明场景的场地
    bool SetField(InkingField* field);
    //获取当前场地
    InkingField* GetField() const noexcept;

protected:
    //在构造函数的末尾调用以将场景注册到场景库中
    void registerToSceneLibrary();

    //按住多久算长按
    float _longPressSeconds = 0.5f;
    //长按候选期内允许的移动量
    float _longPressSlop = 8.0f;

    //每一逻辑帧
    virtual void onTick(double fixedStepSeconds);
    //每一渲染帧
    virtual void onRenderBoundTick(double deltaSeconds);
    //预加载
    virtual bool onPreload();
    //预加载在UI线程运行结束后
    virtual void onPreloadFinished(bool ok);
    //在场景进行渲染之后自己可以再渲染一步
    virtual void onRenderScene(SDL_Renderer* renderer);
    void onTreeBubble(InkingTreeBubble type, InkingWidget* source) noexcept override;

    //渲染
    void Render(SDL_Renderer* renderer);

private:
    friend class InkingSceneLibrary;

    InkingWidget* _singleFocus = nullptr;
    InkingWidget* _broadFocus = nullptr;
    void _initFocus();

    //重建绘制列表
    void sortDrawList();
    //深度优先将一棵子树重建到列表中
    void collectDrawList(InkingWidget* node);

    //按z升序的绘制列表，z越小越先绘制越靠下
    std::vector<InkingWidget*> _drawList;
    std::vector<InkingWidget*> _logicNodes;
    std::uint64_t _logicNodesRebuildCount = 0;
    //延迟构造的登记令牌,登记发生在构造函数体内，不在初始化列表里
    std::optional<SceneRegisterToken> _sceneRegisterToken;
    //骨架结构变更次数，覆盖内容与顺序两类
    std::uint64_t _structureGeneration = 0;
    //正在渲染
    bool _active = false;
    //被库关掉过，不能再注册，也不再活跃
    bool _closed = false;
    //注册被驳回
    bool _rejected = false;

    //指针x,设计坐标
    float _pointerX = 0.0f;
    //指针y，设计坐标
    float _pointerY = 0.0f;
    InkingHitResult queryHitInternal(float designX, float designY) noexcept;
    void ForgetNode(InkingWidget* node) noexcept;
    void ApplySingleFocusInternal(InkingWidget* node) noexcept;
    void ClearSingleFocusToDefault() noexcept;
    InkingWidget* FindDefaultBroadFocus() const noexcept;
    void UpdateBroadFocusFromHover(InkingWidget* hoveredNode) noexcept;
    //左键和右键是否被按着
    InkingPointerDownState _pointerDown{};
    //指针是否在窗口里
    bool _pointerInside = false;
    //上一帧的按下状态
    InkingPointerDownState _pointerWasDown{};
    //本帧的有效按下状态
    InkingPointerDownState _effectiveDown{};
    //这次按下来自鼠标还是触摸
    InkingPointerSource _pointerSource = InkingPointerSource::Mouse;
    //指针脏，指针状态是否发生过改变
    bool _pointerDirty = false;
    //本帧指针落在谁身上
    InkingWidget* _hoveredNode = nullptr;
    //跟据主键和次键区分的捕获槽
    InkingWidget* _pressedNode[InkingPointerButtonCount] = {nullptr, nullptr};
    //基于设计坐标的每个槽的按下点
    InkingMousePoint _pressOrigin[InkingPointerButtonCount]{};
    //长按状态机，记录按里多久以及按下是否有了结果和响应
    struct LongPressState {
        bool resolved = false;
        bool held = false;
        float seconds = 0.0f;
    };
    //本项目实际长按状态
    LongPressState _longPress{};
    //长按已经成立，结果是否派发出去
    bool _longPressPending = false;

    //跨线程的预加载状态
    std::atomic<PreloadState> _preloadState{PreloadState::Idle};
    //UI侧如果已经将预加载的内容收尾，为true
    bool _preloadFinishedNotified = false;

    //自检用，上一次帧末消费时，还有多少节点处于重绘脏的状态
    int _repaintingNodeCount = 0;
    //自检用，上一次帧末消费时，还有多少节点处于命中脏的状态
    int _hitDirtyNodeCount = 0;

    //本场景下的场地
    InkingField* _field = nullptr;

    //本帧滚轮向上的累加量
    float _wheelX = 0.0f;
    //本帧滚轮向下的累加量
    float _wheelY = 0.0f;
    //本帧滚轮是否推送给目标
    bool _wheelDispatched = false;

    //本帧的键盘状态，窗口层喂进来的拷贝，供组件查询
    InkingKeyboardState _keyboardState{};
    //这一帧的键盘事件，派发完由窗口层在帧末清掉InkingKeyboardInput
    std::vector<InkingKeyInputEvent> _keyboardEvents{};
    //上一次派发时是否在打字
    bool _keyboardTyping = false;

    //动画订阅结构体
    struct AnimationSubscriber {
        AnimationSubscribeId handle = 0;
        double interval = 0.0;
        double accumulator = 0.0;
        AnimationCallback callback;
    };
    //动画订阅表
    std::vector<AnimationSubscriber> _animationSubscribers;
    //下一个动画的订阅编号
    AnimationSubscribeId _nextAnimationHandle = 1;
    //场景本地时间
    double _animationSeconds = 0.0;
    //因为丢失太多帧导致丢失的帧不能按时补偿的次数
    std::uint64_t _animationCatchUpDrops = 0;
    //派发到点的动画订阅
    void dispatchAnimations(double deltaSeconds);
};
