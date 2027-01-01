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
#include <input/InkingLongPressGesture.h>

class InkingComponent;
struct SDL_Renderer;
class InkingField;

// 场景节点：管绘制列表、命中、焦点与输入派发、帧推进和预加载
class InkingScene : public InkingWidget {
public:
    // 构造场景，不在基类构造里登记入库（避免调纯虚 GetSceneName）
    InkingScene(InkingWidget* parent, const InkingAnchorData& data);
    // 析构先摘直接子节点断掉对场景的引用，再清焦点槽
    ~InkingScene() override;

    InkingScene(const InkingScene&) = delete;
    InkingScene& operator=(const InkingScene&) = delete;
    InkingScene(InkingScene&&) = delete;
    InkingScene& operator=(InkingScene&&) = delete;

    //场景名。子类在实现时必须提供。
    virtual const std::string& GetSceneName() const noexcept = 0;
    //场景自己就是所属场景，返回 this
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

    //在渲染/命中/派发前统一消费树内的脏布局（帧固定相位惰性重排；幂等，可手动调用立即生效）
    void FlushLayouts();
    //更新绘制列表
    const std::vector<InkingWidget*>& BuildDrawList() noexcept;
    //当前绘制列表里有多少项，自检用
    std::size_t GetDrawItemCount() noexcept;
    //强制重建绘制列表，返回重建后列表里有多少项
    std::size_t RebuildRenderList();

    //线性三态命中：按绘制顺序倒序找最上层命中者，返回 Block/PassThrough/Miss
    InkingHitResult QueryHit(float designX, float designY) noexcept;
    //骨架结构代次，结构脏或节点摘除都会递增
    std::uint64_t GetStructureGeneration() const noexcept;
    //当前逻辑名单里的节点数（自检用）
    std::size_t GetLogicTickNodeCount() const noexcept;
    //逻辑名单累计重建次数（自检用）
    std::uint64_t GetLogicNodesRebuildCount() const noexcept;

    //帧末消费，消费重绘脏和指针脏
    void ConsumeFrameDirty() noexcept;
    InkingWidget* GetHoveredNode() const noexcept { return _hoveredNode; }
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
    //把当前存储的指针与滚轮状态派发给捕获/命中目标与焦点槽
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
        Idle = 0, //还没人要求过
        Queued,   //已受理，任务进了队列还没收尾
        Done,     //onPreload 返回了 true
        Failed,   //onPreload 返回了 false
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

    //当前唯一焦点，只响应自己的输入，没有返回 nullptr
    InkingWidget* GetSingleFocus() const noexcept { return _singleFocus; }
    //当前域焦点，连同子树一起响应输入，没有返回 nullptr
    InkingWidget* GetBroadFocus() const noexcept { return _broadFocus; }

    //声明场景的场地
    bool SetField(InkingField* field);
    //获取当前场地
    InkingField* GetField() const noexcept;

protected:
    //在构造函数的末尾调用以将场景注册到场景库中
    void registerToSceneLibrary();
    //初始化焦点：清空唯一焦点，域焦点设为当前默认域
    void _initFocus();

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
    //接住冒泡上来的树通知（结构脏/摘除/唯一焦点申请）并处理，不再往上传
    void onTreeBubble(InkingTreeBubble type, InkingWidget* source) noexcept override;

    //渲染
    void Render(SDL_Renderer* renderer);

private:
    friend class InkingSceneLibrary;

    //唯一焦点，只响应自己
    InkingWidget* _singleFocus = nullptr;
    //域焦点，对自己和子孙的输入按域规则响应
    InkingWidget* _broadFocus = nullptr;

    //重建绘制列表
    void sortDrawList();
    //深度优先将一棵子树重建到列表中
    void collectDrawList(InkingWidget* node);
    //对 node 子树做一趟脏布局 flush（先本节点再子节点，子表摘除/析构安全），返回本趟是否执行过求解
    bool FlushLayoutsPass(InkingWidget* node);
    //防重入标志：布局写回若触发用户回调再调 BuildDrawList，不会无限套娃重排
    bool _inLayoutFlush = false;

    //按z升序的绘制列表，z越小越先绘制越靠下
    std::vector<InkingWidget*> _drawList;
    //紧凑逻辑名单，与 _drawList 在结构脏重建时一趟同建
    std::vector<InkingWidget*> _logicNodes;
    //逻辑名单重建计数，自检用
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
    //上一次派发时的指针横坐标，用来算按住拖动增量
    float _lastDragX = 0.0f;
    //上一次派发时的指针纵坐标
    float _lastDragY = 0.0f;
    //线性命中内部实现，调用方先保证 _drawList 已对齐
    InkingHitResult queryHitInternal(float designX, float designY) noexcept;
    //节点摘除对账：只清指向该子树的裸指针槽并标结构脏，不发任何回调
    void ForgetNode(InkingWidget* node) noexcept;
    //内部切换唯一焦点并同步最近域（无则默认域），处理焦点进出通知
    void ApplySingleFocusInternal(InkingWidget* node) noexcept;
    //清空唯一焦点并把域焦点回落到默认域
    void ClearSingleFocusToDefault() noexcept;
    //现找默认域：先序 DFS 第一个可见且接受域焦点的节点（不含场景自身）
    InkingWidget* FindDefaultBroadFocus() const noexcept;
    //hover 移入改域：有最近域祖先才改，没有则保持不动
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
    //长按手势小状态机，触摸长按到阈值后转虚拟次键
    InkingLongPressGesture _longPressGesture;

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
