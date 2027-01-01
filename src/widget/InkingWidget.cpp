#include <widget/InkingWidget.h>

#include <cstddef>
#include <cstdio>
#include <utility>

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

bool HitClipLocalRect(const InkingWidget& node, const InkingShapeBounds& bounds,
                      const InkingTransformSpec& transform, float worldX,
                      float worldY) {
    const float centerX = static_cast<float>(node.GetWidth()) * 0.5f;
    const float centerY = static_cast<float>(node.GetHeight()) * 0.5f;
    const InkingVec2 local = InkingInverseTransform(
        transform, worldX - node.GetAbsX(), worldY - node.GetAbsY(), centerX,
        centerY);
    return local.x >= bounds.x && local.y >= bounds.y
        && local.x <= bounds.x + bounds.width
        && local.y <= bounds.y + bounds.height;
}

}  // namespace

InkingWidget::InkingWidget(InkingWidget* parent, const InkingAnchorData& data,
                           Tag tag)
    : InkingAnchor(parent, data),
      _tag(tag),
      _zIndex(ClampZIndex(data.zIndex)),
      _registerOrder(NextRegisterOrder()) {
    AttachToParentChildren();
    if (tag != Tag::Scene) {
        MarkHierarchyDirty();
    }
}

InkingWidget::~InkingWidget() {
    // 拥有者身上的 InkingLayout 成员在派生析构阶段已先析构退订；这里再清空事件兜底，
    // 保证下面基类析构里摘除孩子/发 Detach 时不再回调到任何外部监听者。
    layoutDirtyEvent.Clear();

    // 顺序要点：先把自己从树上摘干净，再销毁自己拥有的节点。
    // 因为所有权与父子关系已解耦，"我拥有的节点"完全可能是"我的父节点"，
    // 先销毁它的话，下面每一步都会踩到已死对象。

    // 1. 本节点被别人拥有时，先让拥有者交出指针，
    //    否则它稍后析构会对着一个已经销毁的对象再销毁一次。
    if (_owner != nullptr) {
        InkingWidget* owner = _owner;
        _owner = nullptr;
        owner->ForgetOwnedNode(this);
    }

    if (GetTag() != Tag::Scene) {
        onTreeBubble(InkingTreeBubble::Detach, this);
    }

    // 2. 自己从父的子表里摘掉，并断掉父指针。
    //    父不拥有本节点，父活着也不会替本节点收尾，只能自己走。
    DetachFromParentChildren();
    _parent = nullptr;

    // 3. 仍然挂在子树下的借用子节点必须清掉 _parent，
    //    否则它们之后的 GetScene / GetAbsX / IsVisibleInTree 会访问已死对象。
    //    先整体清空子表再逐个处理，避免 SetParent 回头改 _children 边遍历边失效。
    const std::vector<InkingWidget*> survivors = _children;
    _children.clear();
    for (InkingWidget* child : survivors) {
        if (child == nullptr) {
            continue;
        }
        if (child->GetParent() == this) {
            child->SetParent(nullptr);
        } else {
            // 半挂接态兜底：父指针不是本节点时没有正规入口可走，
            // 直接断掉，至少不留悬垂父指针。
            child->_parent = nullptr;
        }
    }

    // 4. 销毁本节点拥有的节点。它们会自己从各自的树上摘掉，
    //    不管挂在谁下面 —— 这一步可能递归到本节点的祖先，属正常。
    ClearOwnedChildren();
}

InkingScene* InkingWidget::GetScene() const noexcept {
    InkingWidget* parent = GetParent();
    return parent != nullptr ? parent->GetScene() : nullptr;
}

InkingWidget* InkingWidget::GetParent() const noexcept {
    return static_cast<InkingWidget*>(_parent);
}

const std::vector<InkingWidget*>& InkingWidget::GetChildren() const noexcept {
    return _children;
}

InkingWidget* InkingWidget::AddChild(InkingWidget* child) {
    if (child == nullptr || child == this) {
        return nullptr;
    }
    // 已经是本节点的子节点：什么都不做，也不用重复标脏。
    if (child->GetParent() == this) {
        return child;
    }
    // SetParent 内部已经做了成环检查，失败即父链会成环。
    return child->SetParent(this) ? child : nullptr;
}

InkingWidget* InkingWidget::OwnChild(std::unique_ptr<InkingWidget>&& child) {
    if (child == nullptr) {
        return nullptr;
    }
    InkingWidget* raw = child.get();
    if (raw == this) {
        return nullptr;
    }
    // 一个节点只能有一个拥有者：已经有拥有者就拒绝，
    // 否则两份 unique_ptr 会在各自析构时二次销毁。
    if (raw->_owner != nullptr) {
        return nullptr;
    }
    // 所有权成环会让这批节点永远无人销毁：从本节点沿拥有链向上找，
    // 找到 raw 就说明 raw 已经（间接）拥有本节点。
    for (const InkingWidget* node = this; node != nullptr;
         node = node->_owner) {
        if (node == raw) {
            return nullptr;
        }
    }

    raw->_owner = this;
    _ownedChildren.push_back(std::move(child));
    // 所有权变更不影响渲染也不影响命中：不碰树、不标任何脏。
    return raw;
}

std::unique_ptr<InkingWidget>
InkingWidget::ReleaseOwnedChild(InkingWidget* child) {
    if (child == nullptr) {
        return nullptr;
    }
    for (auto it = _ownedChildren.begin(); it != _ownedChildren.end(); ++it) {
        if (it->get() != child) {
            continue;
        }
        std::unique_ptr<InkingWidget> taken = std::move(*it);
        _ownedChildren.erase(it);
        taken->_owner = nullptr;
        // 交回所有权不动树：节点仍然挂在原来的父下，仍然被绘制与命中。
        return taken;
    }
    return nullptr;
}

std::size_t InkingWidget::ClearOwnedChildren() noexcept {
    const std::size_t count = _ownedChildren.size();
    // 先整体搬走再销毁：销毁过程中子节点析构不会再回头改这个容器。
    std::vector<std::unique_ptr<InkingWidget>> dying =
        std::move(_ownedChildren);
    _ownedChildren.clear();
    for (std::unique_ptr<InkingWidget>& item : dying) {
        // 摘掉反向指针：此刻起由本函数负责销毁，不必再通知拥有者。
        item->_owner = nullptr;
        item.reset();
    }
    return count;
}

std::size_t InkingWidget::GetOwnedChildCount() const noexcept {
    return _ownedChildren.size();
}

InkingWidget* InkingWidget::GetOwner() const noexcept {
    return _owner;
}

void InkingWidget::ForgetOwnedNode(InkingWidget* node) noexcept {
    if (node == nullptr) {
        return;
    }
    for (auto it = _ownedChildren.begin(); it != _ownedChildren.end(); ++it) {
        if (it->get() != node) {
            continue;
        }
        // 只交出指针、不销毁：node 正在析构途中，再销毁一次就是二次销毁。
        it->release();
        _ownedChildren.erase(it);
        return;
    }
}

bool InkingWidget::SetParent(InkingWidget* parent) noexcept {
    if (_parent == parent) {
        return false;
    }
    // 成环检查：parent 不能是自己，也不能是自己的后代，
    // 否则 GetScene / GetAbsX / IsVisibleInTree / ChainDepth 全部死循环。
    for (const InkingWidget* node = parent; node != nullptr;
         node = node->GetParent()) {
        if (node == this) {
            return false;
        }
    }

    if (_parent != nullptr) {
        onTreeBubble(InkingTreeBubble::Detach, this);
    }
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
    if (parent == nullptr) {
        return;
    }
    // 查重：重复挂会让同一个节点在父的子表里出现两次，
    // 画两次、命中两次，析构时还只摘得掉一个。
    for (InkingWidget* sibling : parent->_children) {
        if (sibling == this) {
            return;
        }
    }
    parent->_children.push_back(this);
}

void InkingWidget::DetachFromParentChildren() noexcept {
    InkingWidget* parent = GetParent();
    if (parent == nullptr) {
        return;
    }
    std::vector<InkingWidget*>& siblings = parent->_children;
    // 摘掉全部匹配项，不留悬垂指针。
    for (std::size_t i = 0; i < siblings.size();) {
        if (siblings[i] == this) {
            siblings.erase(siblings.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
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
    // 尺寸变化不冒泡结构脏，但布局必须感知：自己的容器布局变了，祖先的布局也可能因本节点尺寸变化而要重算。
    for (InkingWidget* node = this; node != nullptr; node = node->GetParent()) {
        node->layoutDirtyEvent.Emit(this, true);
    }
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

bool InkingWidget::IsHitDirty() const noexcept {
    return _hitDirty;
}

void InkingWidget::ClearHitDirty() noexcept {
    _hitDirty = false;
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
}

void InkingWidget::MarkHitDirty() noexcept {
    _hitDirty = true;
    onHitDirty();
}

void InkingWidget::MarkRepaintDirty() noexcept {
    _repaintDirty = true;
    _repaintQuietFrames = 0;
}

void InkingWidget::MarkHierarchyDirty() noexcept {
    onTreeBubble(InkingTreeBubble::HierarchyDirty, this);
}

void InkingWidget::onTreeBubble(InkingTreeBubble type, InkingWidget* source) noexcept {
    if (type == InkingTreeBubble::HierarchyDirty || type == InkingTreeBubble::Detach) {
        // 在转发给父亲之前沿途发事件：旧父收到 Detach、新父收到 HierarchyDirty、
        // 嵌套外层祖先也都会收到，监听者只标脏不立即读树。
        layoutDirtyEvent.Emit(source, false);
    }
    if (InkingWidget* parent = GetParent()) {
        parent->onTreeBubble(type, source);
    }
}

void InkingWidget::SetSubtreeClip(bool enabled) noexcept {
    if (_subtreeClip == enabled) {
        return;
    }
    _subtreeClip = enabled;
    MarkHitDirty();
    MarkRepaintDirty();
}

void InkingWidget::MarkStructureChanged() noexcept {
    MarkHitDirty();
    MarkRepaintDirty();
    MarkHierarchyDirty();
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

InkingWidget* InkingWidget::HitTestNode(float worldX, float worldY) noexcept {
    if (!IsVisibleInTree()) {
        return nullptr;
    }
    if (HasSubtreeClip()
        && !HitClipLocalRect(*this, GetSubtreeClipBounds(), GetClipTransform(),
                             worldX, worldY)) {
        return nullptr;
    }

    InkingWidget* block = nullptr;
    for (InkingWidget* child : GetChildren()) {
        if (child == nullptr) {
            continue;
        }
        InkingWidget* hit = child->HitTestNode(worldX, worldY);
        if (hit == nullptr) {
            continue;
        }
        if (hit->IsHitPassThrough()) {
            continue;
        }
        if (block == nullptr || IsAbove(*hit, *block)) {
            block = hit;
        }
    }
    if (block != nullptr) {
        return block;
    }
    return HitTest(worldX, worldY) ? this : nullptr;
}
