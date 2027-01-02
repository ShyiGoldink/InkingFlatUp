#include <scene/InkingScene.h>

#include <detail/InkingGeometry.h>
#include <field/InkingField.h>
#include <layout/InkingLayout.h>
#include <render/InkingBatch.h>
#include <render/InkingTextureCache.h>
#include <InkingConfig.h>
#include <thread/TaskQueue.h>
#include <dataStruct/TaskStruct.h>

#include <algorithm>
#include <any>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

constexpr double kAnimationEpsilon = 1e-9;
constexpr int kMaxAnimationCatchUpPerFrame = 64;
// 同一次 FlushLayouts 内允许的最大收敛趟数：防用户脚本在尺寸钩子里与布局互相对抗造成死循环
constexpr int kMaxLayoutPassesPerFlush = 4;

struct PendingDecoration {
    InkingWidget* node = nullptr;
    float absX = 0.0f;
    float absY = 0.0f;
};

bool NodeInSubtree(InkingWidget* root, InkingWidget* target) noexcept {
    if (root == nullptr || target == nullptr) {
        return false;
    }
    for (InkingWidget* cur = target; cur != nullptr; cur = cur->GetParent()) {
        if (cur == root) {
            return true;
        }
    }
    return false;
}

bool UnderSubtreeOwner(InkingWidget* node) noexcept {
    if (node == nullptr) {
        return false;
    }
    for (InkingWidget* p = node->GetParent(); p != nullptr; p = p->GetParent()) {
        if (p->OwnsSubtreeHit()) {
            return true;
        }
    }
    return false;
}

bool InDrawList(const std::vector<InkingWidget*>& list, InkingWidget* node) noexcept {
    if (node == nullptr) {
        return false;
    }
    for (InkingWidget* item : list) {
        if (item == node) {
            return true;
        }
    }
    return false;
}

InkingWidget* NearestBroadOwner(InkingWidget* node) noexcept {
    for (InkingWidget* cur = node; cur != nullptr; cur = cur->GetParent()) {
        if (cur->AcceptsBroadFocus()) {
            return cur;
        }
    }
    return nullptr;
}

InkingPointerHandler* PointerSink(InkingWidget* node) noexcept {
    return dynamic_cast<InkingPointerHandler*>(node);
}

InkingKeyboardTarget* KeyboardSink(InkingWidget* node) noexcept {
    return dynamic_cast<InkingKeyboardTarget*>(node);
}

// 与 InkingWidget.cpp 的 HitClipLocalRect 同一套逆变换公式，保证递归命中与线性命中裁剪口径一致
bool PointInSubtreeClip(const InkingWidget& clipNode, float worldX, float worldY) noexcept {
    const float centerX = static_cast<float>(clipNode.GetWidth()) * 0.5f;
    const float centerY = static_cast<float>(clipNode.GetHeight()) * 0.5f;
    const InkingShapeBounds bounds = clipNode.GetSubtreeClipBounds();
    const InkingVec2 local = InkingInverseTransform(
        clipNode.GetClipTransform(), worldX - clipNode.GetAbsX(),
        worldY - clipNode.GetAbsY(), centerX, centerY);
    return local.x >= bounds.x && local.y >= bounds.y
        && local.x <= bounds.x + bounds.width && local.y <= bounds.y + bounds.height;
}

bool InsideAncestorClips(const InkingWidget& node, float worldX, float worldY) noexcept {
    for (const InkingWidget* up = node.GetParent(); up != nullptr; up = up->GetParent()) {
        if (up->HasSubtreeClip() && !PointInSubtreeClip(*up, worldX, worldY)) {
            return false;
        }
    }
    return true;
}

}

InkingScene::InkingScene(InkingWidget* parent, const InkingAnchorData& data)
    : InkingWidget(parent, data, Tag::Scene) {
    if (_width <= 0) {
        _width = InkingConfig::GetDesignWidth();
    }
    if (_height <= 0) {
        _height = InkingConfig::GetDesignHeight();
    }
}

InkingScene::~InkingScene() {
    const std::vector<InkingWidget*> children = GetChildren();
    for (InkingWidget* child : children) {
        if (child != nullptr && child->GetParent() == this) {
            child->SetParent(nullptr);
        }
    }
    _singleFocus = nullptr;
    _broadFocus = nullptr;
}

InkingScene* InkingScene::GetScene() const noexcept {
    return const_cast<InkingScene*>(this);
}

void InkingScene::registerToSceneLibrary() {
    _sceneRegisterToken.emplace(GetSceneName(), this);
    switch (_sceneRegisterToken->GetResult()) {
        case InkingSceneLibrary::RegisterResult::Ok:
            break;
        case InkingSceneLibrary::RegisterResult::NameTaken:
            _rejected = true;
            std::fprintf(stderr,
                         "[InkingScene] scene name already registered, rejected\n");
            break;
        case InkingSceneLibrary::RegisterResult::Invalid:
            std::fprintf(stderr, "[InkingScene] invalid scene registration\n");
            break;
    }
}

std::uint64_t InkingScene::GetStructureGeneration() const noexcept {
    return _structureGeneration;
}

std::size_t InkingScene::GetLogicTickNodeCount() const noexcept {
    return _logicNodes.size();
}

std::uint64_t InkingScene::GetLogicNodesRebuildCount() const noexcept {
    return _logicNodesRebuildCount;
}

const std::vector<InkingWidget*>& InkingScene::BuildDrawList() noexcept {
    sortDrawList();
    return _drawList;
}

std::size_t InkingScene::GetDrawItemCount() noexcept {
    sortDrawList();
    return _drawList.size();
}

std::size_t InkingScene::RebuildRenderList() {
    _hierarchyDirty = true;
    ++_structureGeneration;
    sortDrawList();
    return _drawList.size();
}

void InkingScene::FlushLayouts() {
    if (_inLayoutFlush) {
        return;
    }
    struct FlushFlagGuard {
        bool& flag;
        explicit FlushFlagGuard(bool& f) : flag(f) { flag = true; }
        ~FlushFlagGuard() { flag = false; }
    } guard(_inLayoutFlush);

    for (int pass = 0; pass < kMaxLayoutPassesPerFlush; ++pass) {
        if (!FlushLayoutsPass(this)) {
            break;
        }
    }
}

bool InkingScene::FlushLayoutsPass(InkingWidget* node) {
    if (node == nullptr) {
        return false;
    }
    bool ranAny = false;
    if (InkingLayout* layout = node->GetLayout()) {
        if (layout->FlushIfDirty()) {
            ranAny = true;
        }
    }

    const std::vector<InkingWidget*> snapshot = node->GetChildren();
    for (InkingWidget* child : snapshot) {
        if (child == nullptr) {
            continue;
        }
        // 上一节点布局写回若触发用户钩子摘除了兄弟节点，这里只比较指针值，确认还活着挂在 node 下再进入
        const auto& live = node->GetChildren();
        if (std::find(live.begin(), live.end(), child) == live.end()) {
            continue;
        }
        if (FlushLayoutsPass(child)) {
            ranAny = true;
        }
    }
    return ranAny;
}

void InkingScene::sortDrawList() {
    // 布局脏可能只来自尺寸变化（不冒泡 HierarchyDirty），所以放在 _hierarchyDirty 短路之前：
    // QueryHit / Render / DispatchPointer / TickLogic 都会先过这里，保证用到的坐标是排好的。
    FlushLayouts();
    if (!_hierarchyDirty) {
        return;
    }
    _drawList.clear();
    _logicNodes.clear();
    collectDrawList(this);
    std::stable_sort(_drawList.begin(), _drawList.end(),
                     [](const InkingWidget* a, const InkingWidget* b) {
                         return InkingWidget::IsAbove(*b, *a);
                     });
    _hierarchyDirty = false;
    ++_logicNodesRebuildCount;
}

void InkingScene::collectDrawList(InkingWidget* node) {
    if (node == nullptr) {
        return;
    }
    if (node != this) {
        _drawList.push_back(node);
        if (node->WantsLogicTick()) {
            _logicNodes.push_back(node);
        }
    }
    const std::vector<InkingWidget*> children = node->GetChildren();
    for (InkingWidget* child : children) {
        collectDrawList(child);
    }
}

void InkingScene::TickLogic(double fixedStepSeconds) {
    if (_rejected || _closed) {
        return;
    }
    _longPressGesture.Configure(_longPressSeconds, _longPressSlop);
    _longPressGesture.Step(
        _pointerDown.primary, _pointerX, _pointerY,
        _pressOrigin[InkingToIndex(InkingPointerButton::Primary)].x,
        _pressOrigin[InkingToIndex(InkingPointerButton::Primary)].y,
        _pointerSource, static_cast<float>(fixedStepSeconds));
    onTick(fixedStepSeconds);
    sortDrawList();
    const std::uint64_t generation = _structureGeneration;
    for (InkingWidget* node : _logicNodes) {
        if (_structureGeneration != generation) {
            break;
        }
        if (node != nullptr) {
            node->LogicTick(static_cast<float>(fixedStepSeconds));
        }
    }
}

void InkingScene::TickFrame(double deltaSeconds) {
    if (_rejected || _closed || !_active) {
        return;
    }
    const double animationDelta = deltaSeconds > 0.0 ? deltaSeconds : 0.0;
    _animationSeconds += animationDelta;
    dispatchAnimations(animationDelta);
    onRenderBoundTick(animationDelta);
    const std::uint64_t generation = _structureGeneration;
    const std::size_t count = _drawList.size();
    for (std::size_t i = 0; i < count; ++i) {
        if (_structureGeneration != generation) {
            break;
        }
        if (i < _drawList.size() && _drawList[i] != nullptr) {
            _drawList[i]->TickAnimation(static_cast<float>(animationDelta));
        }
    }
}

double InkingScene::AnimationSeconds() const noexcept {
    return _animationSeconds;
}

std::size_t InkingScene::AnimationSubscriberCount() const noexcept {
    std::size_t alive = 0;
    for (const AnimationSubscriber& sub : _animationSubscribers) {
        if (sub.handle != 0) {
            ++alive;
        }
    }
    return alive;
}

std::uint64_t InkingScene::GetAnimationCatchUpDropCount() const noexcept {
    return _animationCatchUpDrops;
}

InkingScene::AnimationSubscribeId InkingScene::SubscribeAnimation(
    double intervalSeconds, AnimationCallback callback) {
    if (!(intervalSeconds > 0.0) || !callback) {
        return 0;
    }
    AnimationSubscriber sub;
    sub.handle = _nextAnimationHandle++;
    sub.interval = intervalSeconds;
    sub.callback = std::move(callback);
    _animationSubscribers.push_back(std::move(sub));
    return _animationSubscribers.back().handle;
}

bool InkingScene::UnsubscribeAnimation(AnimationSubscribeId id) {
    if (id == 0) {
        return false;
    }
    const auto it = std::find_if(
        _animationSubscribers.begin(), _animationSubscribers.end(),
        [id](const AnimationSubscriber& sub) { return sub.handle == id; });
    if (it == _animationSubscribers.end()) {
        return false;
    }
    it->handle = 0;
    it->callback = nullptr;
    return true;
}

void InkingScene::dispatchAnimations(double deltaSeconds) {
    if (_animationSubscribers.empty()) {
        return;
    }
    const auto tombstone = std::remove_if(
        _animationSubscribers.begin(), _animationSubscribers.end(),
        [](const AnimationSubscriber& sub) { return sub.handle == 0; });
    _animationSubscribers.erase(tombstone, _animationSubscribers.end());

    const std::uint64_t generation = _structureGeneration;
    for (std::size_t i = 0; i < _animationSubscribers.size(); ++i) {
        const AnimationSubscribeId handle = _animationSubscribers[i].handle;
        _animationSubscribers[i].accumulator += deltaSeconds;

        int dispatched = 0;
        while (dispatched < kMaxAnimationCatchUpPerFrame) {
            if (i >= _animationSubscribers.size()
                || _animationSubscribers[i].handle != handle) {
                break;
            }
            const double interval = _animationSubscribers[i].interval;
            if (_animationSubscribers[i].accumulator + kAnimationEpsilon
                < interval) {
                break;
            }
            const AnimationCallback callback = _animationSubscribers[i].callback;
            _animationSubscribers[i].accumulator -= interval;
            if (_animationSubscribers[i].accumulator < 0.0) {
                _animationSubscribers[i].accumulator = 0.0;
            }
            if (callback) {
                callback(interval);
            }
            ++dispatched;
            if (_structureGeneration != generation) {
                return;
            }
        }

        if (i < _animationSubscribers.size()
            && _animationSubscribers[i].handle == handle
            && _animationSubscribers[i].accumulator + kAnimationEpsilon
                   >= _animationSubscribers[i].interval) {
            _animationSubscribers[i].accumulator = std::fmod(
                _animationSubscribers[i].accumulator,
                _animationSubscribers[i].interval);
            ++_animationCatchUpDrops;
        }
    }
}

InkingHitResult InkingScene::QueryHit(float designX, float designY) noexcept {
    if (_rejected || _closed) {
        return InkingHitResult{};
    }
    sortDrawList();
    return queryHitInternal(designX, designY);
}

InkingHitResult InkingScene::queryHitInternal(float designX,
                                              float designY) noexcept {
    InkingWidget* passTarget = nullptr;
    for (std::size_t i = _drawList.size(); i > 0; --i) {
        InkingWidget* node = _drawList[i - 1];
        if (node == nullptr || !node->IsVisibleInTree()
            || UnderSubtreeOwner(node)) {
            continue;
        }
        InkingWidget* hit = nullptr;
        if (node->OwnsSubtreeHit() && !node->IsHitPassThrough()) {
            hit = node->HitTestNode(designX, designY);
            if (hit == nullptr && node->HitTest(designX, designY)) {
                hit = node;
            }
        } else if (node->HitTest(designX, designY)) {
            hit = node;
        }
        if (hit == nullptr) {
            continue;
        }
        // 超出祖先裁剪区的子节点不可见也不可点：线性命中与 HitTestNode 一样要过祖先裁剪检查
        if (!InsideAncestorClips(*hit, designX, designY)) {
            continue;
        }
        if (hit->IsHitPassThrough()) {
            if (passTarget == nullptr) {
                passTarget = hit;
            }
            continue;
        }
        return InkingHitResult{InkingHitKind::Block, hit};
    }
    if (passTarget != nullptr) {
        return InkingHitResult{InkingHitKind::PassThrough, passTarget};
    }
    return InkingHitResult{};
}

void InkingScene::onTreeBubble(InkingTreeBubble type, InkingWidget* source) noexcept {
    switch (type) {
        case InkingTreeBubble::HierarchyDirty:
            layoutDirtyEvent.Emit(source, false);
            _hierarchyDirty = true;
            ++_structureGeneration;
            return;
        case InkingTreeBubble::Detach:
            layoutDirtyEvent.Emit(source, false);
            ForgetNode(source);
            return;
        case InkingTreeBubble::SingleFocusRequest:
            ApplySingleFocusInternal(source);
            return;
    }
}

void InkingScene::ForgetNode(InkingWidget* node) noexcept {
    if (node == nullptr) {
        return;
    }
    if (_hoveredNode != nullptr && NodeInSubtree(node, _hoveredNode)) {
        // 离开必达：悬停中的节点被摘除/换父时也要收到 hover(false)，派生类才能复位外观。
        // 析构路径上派生部分已经析构，PointerSink 的动态转换会得到 nullptr，不会回调已死对象。
        InkingWidget* oldHover = _hoveredNode;
        _hoveredNode = nullptr;
        if (InkingPointerHandler* sink = PointerSink(oldHover)) {
            sink->PushPointerHover(false);
        }
    }
    for (std::size_t i = 0; i < InkingPointerButtonCount; ++i) {
        InkingWidget*& slot = _pressedNode[i];
        if (slot != nullptr && NodeInSubtree(node, slot)) {
            InkingWidget* oldPressed = slot;
            slot = nullptr;
            if (InkingPointerHandler* sink = PointerSink(oldPressed)) {
                sink->PushPointerPress(static_cast<InkingPointerButton>(i), false);
            }
        }
    }
    if (_singleFocus != nullptr && NodeInSubtree(node, _singleFocus)) {
        _singleFocus = nullptr;
    }
    if (_broadFocus != nullptr && NodeInSubtree(node, _broadFocus)) {
        _broadFocus = nullptr;
    }
    if (_field != nullptr && NodeInSubtree(node, _field)) {
        _field = nullptr;
    }
    _hierarchyDirty = true;
    ++_structureGeneration;
}

void InkingScene::onTick(double) {}

void InkingScene::onRenderBoundTick(double) {}

bool InkingScene::onPreload() {
    return true;
}

void InkingScene::onPreloadFinished(bool) {}

void InkingScene::onRenderScene(SDL_Renderer*) {}

bool InkingScene::IsRegistered() const noexcept {
    return _sceneRegisterToken.has_value() && _sceneRegisterToken->IsRegistered();
}

bool InkingScene::IsRejected() const noexcept {
    return _rejected;
}

bool InkingScene::IsClosed() const noexcept {
    return _closed;
}

bool InkingScene::IsActive() const noexcept {
    return _active;
}

void InkingScene::MarkClosed() noexcept {
    _closed = true;
    _active = false;
    _sceneRegisterToken.reset();
}

void InkingScene::SetActiveFromLibrary(bool active) noexcept {
    _active = active;
}

InkingScene::PreloadState InkingScene::GetPreloadState() const noexcept {
    return _preloadState.load(std::memory_order_acquire);
}

bool InkingScene::IsPreloaded() const noexcept {
    return GetPreloadState() == PreloadState::Done;
}

bool InkingScene::IsPreloadFailed() const noexcept {
    return GetPreloadState() == PreloadState::Failed;
}

bool InkingScene::IsPreloadFinished() const noexcept {
    const PreloadState state = GetPreloadState();
    return state == PreloadState::Done || state == PreloadState::Failed;
}

bool InkingScene::ConsumePreloadFinish() noexcept {
    if (_preloadFinishedNotified) {
        return false;
    }
    const PreloadState state = GetPreloadState();
    if (state != PreloadState::Done && state != PreloadState::Failed) {
        return false;
    }
    _preloadFinishedNotified = true;
    onPreloadFinished(state == PreloadState::Done);
    return true;
}

bool InkingScene::PreloadNow() {
    if (_closed) {
        return false;
    }
    PreloadState expected = PreloadState::Idle;
    if (!_preloadState.compare_exchange_strong(expected, PreloadState::Queued,
                                               std::memory_order_acq_rel)) {
        return false;
    }
    const bool ok = onPreload();
    _preloadState.store(ok ? PreloadState::Done : PreloadState::Failed,
                        std::memory_order_release);
    ConsumePreloadFinish();
    return true;
}

bool InkingScene::RequestPreload() {
    if (_closed) {
        return false;
    }
    PreloadState expected = PreloadState::Idle;
    if (!_preloadState.compare_exchange_strong(expected, PreloadState::Queued,
                                               std::memory_order_acq_rel)) {
        return false;
    }
    InkingTask<std::any> task;
    task.action = [this](const std::vector<std::any>&) -> std::any {
        const bool ok = onPreload();
        _preloadState.store(ok ? PreloadState::Done : PreloadState::Failed,
                            std::memory_order_release);
        return std::any{};
    };
    InkingTaskQueue::instance().addTask(std::move(task));
    return true;
}

void InkingScene::Render(SDL_Renderer* renderer) {
    if (renderer == nullptr || _rejected || _closed) {
        return;
    }
    sortDrawList();
    inking_detail::BeginFrame(renderer);
    // 必须在 BeginFrame 之后：超预算时内部会调 FlushGeometry()，批帧得先开着
    inking_detail::BeginTextureFrame(renderer);

    bool clipActive = false;
    InkingShapeBounds activeClip{};
    const auto applyClip = [&](bool want, const InkingShapeBounds& rect) {
        const bool same = want && clipActive && rect.x == activeClip.x
            && rect.y == activeClip.y && rect.width == activeClip.width
            && rect.height == activeClip.height;
        if (want == clipActive && (same || !want)) {
            return;
        }
        if (want) {
            inking_detail::SetClipRect(renderer, rect);
        } else {
            inking_detail::ClearClipRect(renderer);
        }
        clipActive = want;
        activeClip = rect;
    };

    std::vector<PendingDecoration> pending;
    const auto flushDecorations = [&](InkingWidget* current) {
        while (!pending.empty()) {
            PendingDecoration& back = pending.back();
            const bool inside = current != nullptr
                && NodeInSubtree(back.node, current);
            if (inside) {
                break;
            }
            InkingShapeBounds decorationClip{};
            const bool wantClip =
                inking_detail::AncestorClipInDevice(*back.node, decorationClip);
            applyClip(wantClip, decorationClip);
            back.node->SubmitDecorationToRenderer(renderer, back.absX,
                                                  back.absY);
            pending.pop_back();
        }
    };

    for (InkingWidget* node : _drawList) {
        flushDecorations(node);
        if (node == nullptr || !node->IsVisibleInTree()) {
            continue;
        }
        const float absX = node->GetAbsX();
        const float absY = node->GetAbsY();
        InkingShapeBounds wantedClip{};
        const bool wantClip =
            inking_detail::AncestorClipInDevice(*node, wantedClip);
        applyClip(wantClip, wantedClip);
        node->SubmitToRenderer(renderer, absX, absY);
        if (node->HasRenderDecoration()) {
            pending.push_back(PendingDecoration{node, absX, absY});
        }
    }
    flushDecorations(nullptr);
    if (clipActive) {
        inking_detail::ClearClipRect(renderer);
    }
    onRenderScene(renderer);
    inking_detail::EndFrame();
}

bool InkingScene::SetField(InkingField* field) {
    if (field == _field) {
        return field != nullptr;
    }
    if (field == nullptr) {
        _field = nullptr;
        return true;
    }
    if (field->GetParent() != this) {
        std::fprintf(stderr, "[InkingScene] SetField rejected: not direct child\n");
        return false;
    }
    for (InkingWidget* node = field->GetParent(); node != nullptr;
         node = node->GetParent()) {
        if (!node->GetSubtreeTransform().IsIdentity()) {
            std::fprintf(stderr, "[InkingScene] SetField rejected: ancestor transform\n");
            return false;
        }
    }
    field->ChangeZIndex(InkingZIndex::background);
    _field = field;
    return true;
}

InkingField* InkingScene::GetField() const noexcept {
    return _field;
}

InkingWidget* InkingScene::FindDefaultBroadFocus() const noexcept {
    const auto search = [](const auto& self,
                           const std::vector<InkingWidget*>& children)
        -> InkingWidget* {
        for (InkingWidget* child : children) {
            if (child == nullptr || !child->IsVisibleInTree()) {
                continue;
            }
            if (child->AcceptsBroadFocus()) {
                return child;
            }
            InkingWidget* deep = self(self, child->GetChildren());
            if (deep != nullptr) {
                return deep;
            }
        }
        return nullptr;
    };
    return search(search, GetChildren());
}

void InkingScene::ApplySingleFocusInternal(InkingWidget* node) noexcept {
    if (node == nullptr || _singleFocus == node) {
        return;
    }
    InkingWidget* owner = NearestBroadOwner(node);
    InkingWidget* newBroad = owner != nullptr ? owner : FindDefaultBroadFocus();
    InkingWidget* old = _singleFocus;
    _singleFocus = node;
    if (old != nullptr) {
        if (InkingKeyboardTarget* t = KeyboardSink(old)) {
            t->PushFocusChanged(false);
        }
    }
    if (_singleFocus == node) {
        if (InkingKeyboardTarget* t = KeyboardSink(node)) {
            t->PushFocusChanged(true);
            t->PushTypingChanged(_keyboardState.IsTyping());
        }
        if (_singleFocus == node) {
            _broadFocus = newBroad;
        }
    }
}

void InkingScene::ClearSingleFocusToDefault() noexcept {
    InkingWidget* old = _singleFocus;
    _singleFocus = nullptr;
    if (old != nullptr) {
        if (InkingKeyboardTarget* t = KeyboardSink(old)) {
            t->PushFocusChanged(false);
        }
    }
    _broadFocus = FindDefaultBroadFocus();
}

void InkingScene::UpdateBroadFocusFromHover(InkingWidget* hoveredNode) noexcept {
    if (hoveredNode == nullptr) {
        return;
    }
    InkingWidget* owner = NearestBroadOwner(hoveredNode);
    if (owner != nullptr) {
        _broadFocus = owner;
    }
}

void InkingScene::_initFocus() {
    _singleFocus = nullptr;
    _broadFocus = FindDefaultBroadFocus();
}

void InkingScene::SetPointerState(float designX, float designY,
                                  const InkingPointerDownState& down, bool inside,
                                  InkingPointerSource source) noexcept {
    if (down.primary && !_pointerDown.primary) {
        _pointerSource = source;
    }
    for (std::size_t i = 0; i < InkingPointerButtonCount; ++i) {
        const auto button = static_cast<InkingPointerButton>(i);
        if (down.IsDown(button) && !_pointerDown.IsDown(button)) {
            _pressOrigin[i] = InkingMousePoint{designX, designY};
        }
    }
    const bool changed = (designX != _pointerX) || (designY != _pointerY)
        || (down != _pointerDown) || (inside != _pointerInside);
    _pointerX = designX;
    _pointerY = designY;
    _pointerDown = down;
    _pointerInside = inside;
    _effectiveDown = _pointerDown;
    if (changed) {
        _pointerDirty = true;
    }
}

void InkingScene::SetPointerWheel(float deltaX, float deltaY) noexcept {
    _wheelX += deltaX;
    _wheelY += deltaY;
}

float InkingScene::GetPointerX() const noexcept { return _pointerX; }
float InkingScene::GetPointerY() const noexcept { return _pointerY; }
bool InkingScene::IsPointerDown() const noexcept { return _pointerDown.primary; }
bool InkingScene::IsSecondaryPointerDown() const noexcept { return _effectiveDown.secondary; }
const InkingPointerDownState& InkingScene::GetPointerDown() const noexcept { return _effectiveDown; }

InkingMousePoint InkingScene::GetPressOrigin(InkingPointerButton button) const noexcept {
    return _pressOrigin[InkingToIndex(button)];
}

bool InkingScene::IsPointerInside() const noexcept { return _pointerInside; }
float InkingScene::GetPointerWheelX() const noexcept { return _wheelX; }
float InkingScene::GetPointerWheelY() const noexcept { return _wheelY; }

InkingWidget* InkingScene::GetPressedNode() const noexcept {
    return _pressedNode[InkingToIndex(InkingPointerButton::Primary)];
}

InkingWidget* InkingScene::GetSecondaryPressedNode() const noexcept {
    return _pressedNode[InkingToIndex(InkingPointerButton::Secondary)];
}

void InkingScene::SetKeyboardInput(const InkingKeyboardInput& input) noexcept {
    _keyboardState = input.GetState();
    _keyboardEvents = input.GetFrameEvents();
}

const InkingKeyboardState& InkingScene::GetKeyboardState() const noexcept {
    return _keyboardState;
}

void InkingScene::ConsumeFrameDirty() noexcept {
    if (_rejected || _closed) {
        return;
    }
    _repaintingNodeCount = 0;
    _hitDirtyNodeCount = 0;
    for (InkingWidget* node : _drawList) {
        if (node == nullptr) {
            continue;
        }
        node->ConsumeDirtyFrame();
        if (node->IsRepaintDirty()) {
            ++_repaintingNodeCount;
        }
        if (node->IsHitDirty()) {
            ++_hitDirtyNodeCount;
        }
    }
    _pointerDirty = false;
    _wheelX = 0.0f;
    _wheelY = 0.0f;
    _wheelDispatched = false;
}

int InkingScene::GetRepaintingNodeCount() const noexcept {
    return _repaintingNodeCount;
}

int InkingScene::GetHitDirtyNodeCount() const noexcept {
    return _hitDirtyNodeCount;
}

bool InkingScene::IsPointerDirty() const noexcept {
    return _pointerDirty;
}

void InkingScene::DispatchPointer() {
    if (_rejected || _closed) {
        return;
    }
    sortDrawList();
    const std::vector<InkingWidget*> drawSnapshot = _drawList;

    auto alive = [&](InkingWidget* node) -> bool {
        return node != nullptr && InDrawList(drawSnapshot, node);
    };

    bool longPressDecided = false;
    InkingWidget* longPressTarget = nullptr;
    if (_longPressGesture.ConsumeTriggered()) {
        longPressDecided = true;
        const InkingMousePoint origin =
            _pressOrigin[InkingToIndex(InkingPointerButton::Primary)];
        _pressOrigin[InkingToIndex(InkingPointerButton::Secondary)] = origin;
        if (_pointerInside) {
            longPressTarget =
                queryHitInternal(origin.x, origin.y).target;
        }
        InkingWidget* primarySlot =
            _pressedNode[InkingToIndex(InkingPointerButton::Primary)];
        if (InkingPointerHandler* sink = PointerSink(primarySlot)) {
            sink->PushPointerPress(InkingPointerButton::Primary, false);
        }
        _pressedNode[InkingToIndex(InkingPointerButton::Primary)] = nullptr;
        _pointerDirty = true;
    }

    _effectiveDown = _pointerDown;
    if (_longPressGesture.IsHeld() && _pointerDown.primary) {
        _effectiveDown.secondary = true;
    }

    InkingWidget* topmost =
        _pointerInside ? queryHitInternal(_pointerX, _pointerY).target : nullptr;
    if (longPressDecided) {
        topmost = longPressTarget;
    }
    if (!alive(topmost)) {
        topmost = nullptr;
    }

    for (std::size_t i = 0; i < InkingPointerButtonCount; ++i) {
        const auto button = static_cast<InkingPointerButton>(i);
        const bool isDown = _effectiveDown.IsDown(button);
        const bool wasDown = _pointerWasDown.IsDown(button);
        const bool justPressed = isDown && !wasDown;
        const bool justReleased = !isDown && wasDown;
        InkingWidget*& slot = _pressedNode[i];

        if (justPressed) {
            slot = alive(topmost) ? topmost : nullptr;
            if (button == InkingPointerButton::Primary) {
                _lastDragX = _pointerX;
                _lastDragY = _pointerY;
                if (slot != nullptr) {
                    ApplySingleFocusInternal(slot);
                } else {
                    ClearSingleFocusToDefault();
                }
            }
            if (!alive(slot)) {
                slot = nullptr;
            }
            if (InkingPointerHandler* sink = PointerSink(slot)) {
                sink->PushPointerPress(button, true);
            }
        }

        const bool captureAborted = (slot != nullptr) && !_pointerInside;
        if (justReleased || captureAborted) {
            InkingWidget* pressed = alive(slot) ? slot : nullptr;
            const bool stillOnIt = justReleased && pressed != nullptr
                && pressed == topmost && alive(topmost) && _pointerInside;
            const InkingMousePoint origin = _pressOrigin[i];
            slot = nullptr;
            if (pressed != nullptr) {
                if (InkingPointerHandler* sink = PointerSink(pressed)) {
                    sink->PushPointerPress(button, false);
                }
                if (stillOnIt && alive(pressed)) {
                    if (InkingPointerHandler* sink = PointerSink(pressed)) {
                        sink->PushPointerClick(button, origin.x, origin.y);
                    }
                }
            }
            if (button == InkingPointerButton::Secondary) {
                _longPressGesture.ReleaseHeld();
            }
        }
    }
    _pointerWasDown = _effectiveDown;

    if (!alive(topmost)) {
        topmost = nullptr;
    }

    InkingWidget* primaryCapture =
        _pressedNode[InkingToIndex(InkingPointerButton::Primary)];
    InkingWidget* hoverTarget =
        (primaryCapture != nullptr && topmost != primaryCapture)
            ? nullptr
            : topmost;

    if (_hoveredNode != hoverTarget) {
        InkingWidget* oldHover = alive(_hoveredNode) ? _hoveredNode : nullptr;
        _hoveredNode = nullptr;
        if (InkingPointerHandler* oldSink = PointerSink(oldHover)) {
            oldSink->PushPointerHover(false);
        }
        hoverTarget = alive(hoverTarget) ? hoverTarget : nullptr;
        _hoveredNode = hoverTarget;
        if (InkingPointerHandler* newSink = PointerSink(hoverTarget)) {
            newSink->PushPointerHover(true);
        }
        UpdateBroadFocusFromHover(_hoveredNode);
    }

    primaryCapture = _pressedNode[InkingToIndex(InkingPointerButton::Primary)];
    if (primaryCapture != nullptr && _pointerInside && alive(primaryCapture)) {
        const float dragDx = _pointerX - _lastDragX;
        const float dragDy = _pointerY - _lastDragY;
        if ((dragDx != 0.0f || dragDy != 0.0f)) {
            if (InkingPointerHandler* sink = PointerSink(primaryCapture)) {
                sink->PushPointerDrag(_pointerX, _pointerY, dragDx, dragDy);
            }
        }
    }
    _lastDragX = _pointerX;
    _lastDragY = _pointerY;

    if (!_wheelDispatched && (_wheelX != 0.0f || _wheelY != 0.0f)) {
        _wheelDispatched = true;
        if (_pointerInside) {
            InkingWidget* candidates[2] = {_singleFocus, _broadFocus};
            for (InkingWidget* cand : candidates) {
                if (cand != nullptr && cand->IsVisibleInTree()
                    && cand->WantsPointerWheel()) {
                    if (InkingPointerHandler* sink = PointerSink(cand)) {
                        sink->PushPointerWheel(_wheelX, _wheelY);
                        break;
                    }
                }
            }
        }
    }
}

void InkingScene::DispatchKeyboard() {
    if (_rejected || _closed) {
        return;
    }
    if (_singleFocus != nullptr
        && (!_singleFocus->IsVisibleInTree() || _singleFocus->GetScene() != this)) {
        _singleFocus = nullptr;
    }
    if (_broadFocus != nullptr
        && (!_broadFocus->IsVisibleInTree() || _broadFocus->GetScene() != this)) {
        _broadFocus = nullptr;
    }

    const auto supportsKeyboard = [](InkingWidget* node)
        -> InkingKeyboardTarget* {
        if (node == nullptr || !node->IsVisibleInTree()) {
            return nullptr;
        }
        InkingKeyboardTarget* target = KeyboardSink(node);
        if (target != nullptr && target->WantsKeyboardFocus()) {
            return target;
        }
        return nullptr;
    };

    const bool typing = _keyboardState.IsTyping();
    if (typing != _keyboardTyping) {
        InkingKeyboardTarget* target = supportsKeyboard(_singleFocus);
        if (target == nullptr) {
            target = supportsKeyboard(_broadFocus);
        }
        if (target != nullptr) {
            target->PushTypingChanged(typing);
        }
        _keyboardTyping = typing;
    }

    const std::vector<InkingKeyInputEvent> events = _keyboardEvents;
    for (std::size_t i = 0; i < events.size(); ++i) {
        InkingKeyboardTarget* target = supportsKeyboard(_singleFocus);
        if (target == nullptr) {
            target = supportsKeyboard(_broadFocus);
        }
        if (target == nullptr) {
            return;
        }
        const InkingKeyInputEvent& ev = events[i];
        switch (ev.kind) {
            case InkingKeyInputEvent::Kind::Down:
                target->PushKeyDown(ev.key);
                break;
            case InkingKeyInputEvent::Kind::Up:
                target->PushKeyUp(ev.key);
                break;
            case InkingKeyInputEvent::Kind::Text:
                target->PushTextInput(ev.text);
                break;
        }
    }
}
