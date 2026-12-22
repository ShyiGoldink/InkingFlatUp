#include <widget/InkingWidget.h>

#include <scene/InkingScene.h>

#include <cstddef>
#include <cstdio>

namespace {

int NextRegisterOrder() {
    static int counter = 0;
    return ++counter;
}

int ClampZIndex(int zIndex) {
    return zIndex < InkingZIndex::background ? InkingZIndex::background : zIndex;
}

int ChainDepth(const InkingWidget& node) noexcept {
    int depth = 0;
    for (const InkingWidget* p = node.GetParent(); p != nullptr;
         p = p->GetParent()) {
        ++depth;
    }
    return depth;
}

}  // namespace

InkingWidget::InkingWidget(InkingWidget* parent, const InkingAnchorData& data,
                           Tag tag)
    : InkingAnchor(parent, data),
      _tag(tag),
      _zIndex(ClampZIndex(data.zIndex)),
      _registerOrder(NextRegisterOrder()) {
    AttachToParentChildren();
    MarkHierachyDirty();
}

InkingWidget::~InkingWidget() {
    _ownedChildren.clear();
    if (GetTag() != Tag::Scene) {
        MarkHierachyDirty();
    }
    DetachFromParentChildren();
}

InkingScene* InkingWidget::GetScene() const noexcept {
    const InkingWidget* node = this;
    while (node != nullptr) {
        if (node->GetTag() == Tag::Scene) {
            return static_cast<InkingScene*>(const_cast<InkingWidget*>(node));
        }
        node = node->GetParent();
    }
    return nullptr;
}

InkingWidget* InkingWidget::GetParent() const noexcept {
    return static_cast<InkingWidget*>(_parent);
}

const std::vector<InkingWidget*>& InkingWidget::GetChildren() const noexcept {
    return _children;
}

InkingWidget* InkingWidget::AddChild(std::unique_ptr<InkingWidget> child) {
    if (child == nullptr) {
        return nullptr;
    }
    InkingWidget* raw = child.get();
    _ownedChildren.push_back(std::move(child));
    raw->SetParent(this);
    return raw;
}

std::unique_ptr<InkingWidget> InkingWidget::RemoveChild(InkingWidget* child) {
    if (child == nullptr) {
        return nullptr;
    }
    for (auto it = _ownedChildren.begin(); it != _ownedChildren.end(); ++it) {
        if (it->get() != child) {
            continue;
        }
        std::unique_ptr<InkingWidget> taken = std::move(*it);
        _ownedChildren.erase(it);
        taken->SetParent(nullptr);
        return taken;
    }
    return nullptr;
}

std::size_t InkingWidget::ClearChildren() noexcept {
    const std::size_t count = _ownedChildren.size();
    while (!_ownedChildren.empty()) {
        std::unique_ptr<InkingWidget> item = std::move(_ownedChildren.back());
        _ownedChildren.pop_back();
        item->SetParent(nullptr);
        item.reset();
    }
    return count;
}

std::size_t InkingWidget::GetOwnedChildCount() const noexcept {
    return _ownedChildren.size();
}

bool InkingWidget::SetParent(InkingWidget* parent) noexcept {
    if (_parent == parent) {
        return false;
    }

    MarkHierachyDirty();
    DetachFromParentChildren();

    _parent = parent;
    AttachToParentChildren();

    // 归属已经落到新父链上，这里标的两档脏与新场景的结构脏都以新归属为准。
    MarkStructureChanged();
    onParentChanged(parent);
    return true;
}

void InkingWidget::AttachToParentChildren() noexcept {
    InkingWidget* parent = GetParent();
    if (parent != nullptr) {
        parent->_children.push_back(this);
    }
}

void InkingWidget::DetachFromParentChildren() noexcept {
    InkingWidget* parent = GetParent();
    if (parent == nullptr) {
        return;
    }
    std::vector<InkingWidget*>& siblings = parent->_children;
    for (std::size_t i = 0; i < siblings.size(); ++i) {
        if (siblings[i] == this) {
            siblings.erase(siblings.begin()
                           + static_cast<std::ptrdiff_t>(i));
            return;
        }
    }
}

int InkingWidget::GetWidth() const noexcept {
    return _width;
}

int InkingWidget::GetHeight() const noexcept {
    return _height;
}

float InkingWidget::GetAbsX() const noexcept {
    const InkingWidget* parent = GetParent();
    if (parent == nullptr) {
        return _offsetX;
    }
    return parent->GetAbsX() + GetX();
}

float InkingWidget::GetAbsY() const noexcept {
    const InkingWidget* parent = GetParent();
    if (parent == nullptr) {
        return _offsetY;
    }
    return parent->GetAbsY() + GetY();
}

bool InkingWidget::Resize(int width, int height) noexcept {
    const bool changeWidth =
        (width != InkingResize::none) && (width >= 0) && (width != _width);
    const bool changeHeight =
        (height != InkingResize::none) && (height >= 0) && (height != _height);
    if (!changeWidth && !changeHeight) {
        return false;
    }
    if (changeWidth) {
        _width = width;
    }
    if (changeHeight) {
        _height = height;
    }

    // 几何改动只标命中脏与重绘脏，不触碰树与绘制列表的成员/顺序。
    MarkHitDirty();
    MarkRepaintDirty();
    onSizeChanged();
    return true;
}

bool InkingWidget::ChangeSelfAnchor(const InkingAnchorPoint& anchor) noexcept {
    if (_selfAnchor.x == anchor.x && _selfAnchor.y == anchor.y) {
        return false;
    }
    _selfAnchor = anchor;
    MarkHitDirty();
    MarkRepaintDirty();
    onSelfAnchorChanged();
    return true;
}

bool InkingWidget::ChangeTraceAnchor(const InkingAnchorPoint& anchor) noexcept {
    if (_traceAnchor.x == anchor.x && _traceAnchor.y == anchor.y) {
        return false;
    }
    _traceAnchor = anchor;
    MarkHitDirty();
    MarkRepaintDirty();
    onTraceAnchorChanged();
    return true;
}

bool InkingWidget::ChangeOffset(float offsetX, float offsetY) noexcept {
    if (_offsetX == offsetX && _offsetY == offsetY) {
        return false;
    }
    _offsetX = offsetX;
    _offsetY = offsetY;
    MarkHitDirty();
    MarkRepaintDirty();
    onOffsetChanged();
    return true;
}

bool InkingWidget::SetVisible(bool visible) noexcept {
    if (_visible == visible) {
        return false;
    }
    _visible = visible;
    MarkStructureChanged();
    onVisibleChanged(visible);
    return true;
}

int InkingWidget::GetZIndex() const noexcept {
    return _zIndex;
}

int InkingWidget::GetRegisterOrder() const noexcept {
    return _registerOrder;
}

bool InkingWidget::ChangeZIndex(int zIndex) noexcept {
    const int clamped = ClampZIndex(zIndex);
    if (_zIndex == clamped) {
        return false;
    }
    _zIndex = clamped;
    MarkStructureChanged();
    onZIndexChanged(clamped);
    return true;
}

bool InkingWidget::IsAbove(const InkingWidget& a,
                           const InkingWidget& b) noexcept {
    if (&a == &b) {
        return false;
    }

    const int depthA = ChainDepth(a);
    const int depthB = ChainDepth(b);
    const InkingWidget* pa = &a;
    const InkingWidget* pb = &b;
    int da = depthA;
    int db = depthB;

    while (da > db) {
        pa = pa->GetParent();
        --da;
    }
    while (db > da) {
        pb = pb->GetParent();
        --db;
    }

    if (pa == pb) {
        return depthA > depthB;
    }

    for (;;) {
        const InkingWidget* qa = pa->GetParent();
        const InkingWidget* qb = pb->GetParent();
        if (qa == qb) {
            break;
        }
        if (qa == nullptr || qb == nullptr) {
            return (pa->_zIndex != pb->_zIndex)
                ? pa->_zIndex > pb->_zIndex
                : pa->_registerOrder > pb->_registerOrder;
        }
        pa = qa;
        pb = qb;
    }

    if (pa->_zIndex != pb->_zIndex) {
        return pa->_zIndex > pb->_zIndex;
    }
    return pa->_registerOrder > pb->_registerOrder;
}

float InkingWidget::GetDeviceWidth() const noexcept {
    return static_cast<float>(GetWidth()) * GetMagnification();
}

float InkingWidget::GetDeviceHeight() const noexcept {
    return static_cast<float>(GetHeight()) * GetMagnification();
}

void InkingWidget::SetMagnification(float magnification) noexcept {
    if (magnification > 0.0f) {
        _magnification = magnification;
    }
}

bool InkingWidget::IsDirty() const noexcept {
    return _dirty;
}

void InkingWidget::ClearDirty() noexcept {
    _dirty = false;
    _hitQuietFrames = 0;
}

bool InkingWidget::IsRepaintDirty() const noexcept {
    return _repaintDirty;
}

void InkingWidget::ClearRepaintDirty() noexcept {
    _repaintDirty = false;
    _repaintQuietFrames = 0;
}

void InkingWidget::ConsumeDirtyFrame() noexcept {
    if (_repaintDirty) {
        ++_repaintQuietFrames;
        if (_repaintQuietFrames >= kRepaintQuietFrames) {
            _repaintDirty = false;
            _repaintQuietFrames = 0;
        }
    }
    if (_dirty) {
        ++_hitQuietFrames;
        if (_hitQuietFrames >= kHitQuietFrames) {
            _dirty = false;
            _hitQuietFrames = 0;
        }
    }
}

void InkingWidget::MarkHitDirty() noexcept {
    _dirty = true;
    _hitQuietFrames = 0;
    onHitDirty();
}

void InkingWidget::MarkRepaintDirty() noexcept {
    _repaintDirty = true;
    _repaintQuietFrames = 0;
}

void InkingWidget::MarkHierachyDirty() noexcept {
    // 结构脏由场景消费并重建扁平绘制列表；InkingScene 的接入点尚未搬运。
}

void InkingWidget::MarkStructureChanged() noexcept {
    MarkHitDirty();
    MarkRepaintDirty();
    MarkHierachyDirty();
}

void InkingWidget::onLogicTick(float /*deltaSeconds*/) {}

void InkingWidget::onSizeChanged() {}

void InkingWidget::onSelfAnchorChanged() {}

void InkingWidget::onTraceAnchorChanged() {}

void InkingWidget::onOffsetChanged() {}

void InkingWidget::onZIndexChanged(int /*zIndex*/) {}

void InkingWidget::onParentChanged(InkingWidget* /*parent*/) {}

void InkingWidget::onVisibleChanged(bool /*visible*/) {}

void InkingWidget::onHitDirty() {}

void InkingWidget::onAnimationTick(float /*deltaSeconds*/) {}

void InkingWidget::WarnIfZeroSize(const char* moduleName) const {
    if (_width > 0 && _height > 0) {
        return;
    }
    std::fprintf(stderr,
                 "[InkingWidget] %s: size is zero (%d x %d), node is invisible "
                 "and cannot be hit\n",
                 moduleName != nullptr ? moduleName : "unknown", _width, _height);
}
