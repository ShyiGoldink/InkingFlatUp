#include <scene/InkingScene.h>
#include <field/InkingField.h>

#include <cstdio>
#include <vector>

namespace {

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

}

InkingScene::InkingScene(InkingWidget* parent, const InkingAnchorData& data)
    : InkingWidget(parent, data, Tag::Scene) {}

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

std::uint64_t InkingScene::GetStructureGeneration() const noexcept {
    return _structureGeneration;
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
    if (renderer == nullptr) {
        return;
    }
}
