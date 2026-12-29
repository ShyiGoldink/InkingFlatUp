#include <scene/InkingScene.h>

#include <field/InkingField.h>
#include <InkingConfig.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace {

constexpr double kAnimationEpsilon = 1e-9;
constexpr int kMaxAnimationCatchUpPerFrame = 64;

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

void InkingScene::sortDrawList() {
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
            _hierarchyDirty = true;
            ++_structureGeneration;
            return;
        case InkingTreeBubble::Detach:
            ForgetNode(source);
            return;
        case InkingTreeBubble::SingleFocusRequest:
            return;
    }
}

void InkingScene::ForgetNode(InkingWidget* node) noexcept {
    if (node == nullptr) {
        return;
    }
    if (_hoveredNode != nullptr && NodeInSubtree(node, _hoveredNode)) {
        _hoveredNode = nullptr;
    }
    for (InkingWidget*& slot : _pressedNode) {
        if (slot != nullptr && NodeInSubtree(node, slot)) {
            slot = nullptr;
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
    return false;
}

void InkingScene::Render(SDL_Renderer* renderer) {
    if (renderer == nullptr || _rejected || _closed) {
        return;
    }
    sortDrawList();

    std::vector<PendingDecoration> pending;
    const auto flushDecorations = [&](InkingWidget* current) {
        while (!pending.empty()) {
            PendingDecoration& back = pending.back();
            const bool inside = current != nullptr
                && NodeInSubtree(back.node, current);
            if (inside) {
                break;
            }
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
        node->SubmitToRenderer(renderer, absX, absY);
        if (node->HasRenderDecoration()) {
            pending.push_back(PendingDecoration{node, absX, absY});
        }
    }
    flushDecorations(nullptr);
    onRenderScene(renderer);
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
