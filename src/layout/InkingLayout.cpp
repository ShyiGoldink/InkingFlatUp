#include <layout/InkingLayout.h>

#include <layout/InkingLayoutSolver.h>
#include <widget/InkingWidget.h>

#include <algorithm>
#include <utility>
#include <vector>

InkingLayout::InkingLayout(InkingWidget& owner, const InkingLayoutSpec& spec)
    : _owner(&owner), _spec(spec) {
    // 非虚开关，构造期调用安全：开启拥有者子树裁剪，保证 2px 下限溢出与 Grid 框外顺延不可见。
    owner.SetSubtreeClip(true);
    owner._layout = this;
    _token = owner.layoutDirtyEvent.Subscribe(
        [this](InkingWidget* source, bool sizeChanged) {
            OnSourceDirty(source, sizeChanged);
        });
}

InkingLayout::InkingLayout(InkingWidget& owner, int horizontalCount, int verticalCount,
                           InkingLayoutMode mode, InkingLayoutFillMode fillMode,
                           float horizontalGap, float verticalGap)
    : InkingLayout(owner,
                   InkingLayoutSpec{horizontalCount, verticalCount, mode, fillMode,
                                    horizontalGap, verticalGap}) {}

InkingLayout::~InkingLayout() {
    if (_owner != nullptr) {
        if (_token != 0) {
            _owner->layoutDirtyEvent.Unsubscribe(_token);
            _token = 0;
        }
        if (_owner->_layout == this) {
            _owner->_layout = nullptr;
        }
    }
}

void InkingLayout::SetSpec(const InkingLayoutSpec& spec) noexcept {
    _spec = spec;
    MarkDirty();
}

void InkingLayout::OnSourceDirty(InkingWidget* /*source*/, bool /*sizeChanged*/) noexcept {
    // 纪律：回调只置脏位，不分配内存、不解引用 source（Detach 时 source 派生部分可能已析构）、
    // 不立即求解。布局写回期间（_applying）自身引发的 Resize/锚点通知忽略，防自触发回路。
    if (!_applying) {
        _dirty = true;
    }
}

bool InkingLayout::FlushIfDirty() {
    if (!_dirty || _applying || _owner == nullptr) {
        return false;
    }

    _dirty = false;
    {
        struct ApplyingGuard {
            bool& flag;
            explicit ApplyingGuard(bool& f) : flag(f) { flag = true; }
            ~ApplyingGuard() { flag = false; }
        } guard(_applying);

        const int pw = _owner->GetWidth();
        const int ph = _owner->GetHeight();
        if (pw <= 0 || ph <= 0) {
            // 容器尺寸为 0 时无法算锚点比例，不除零；脏位已清，之后容器 Resize 会通过事件重新标脏。
            // 空转求解：没写回任何东西，也不通知 onLayoutDone。
            return true;
        }

        // 1. 快照当前可见直接子节点（顺序 = GetChildren() 挂接顺序），先读完所有输入再做任何写回，
        //    避免写回引发的回调干扰后续孩子的读取。
        std::vector<InkingWidget*> targets;
        std::vector<InkingLayoutItemInput> inputs;
        std::vector<int> naturalWs;
        std::vector<int> naturalHs;
        for (InkingWidget* child : _owner->GetChildren()) {
            if (child == nullptr || !child->IsVisible()) {
                continue;  // 不可见子节点不参与排布，保持其原位置尺寸不动；重新可见时结构脏会触发重排
            }
            const int curW = child->GetWidth();
            const int curH = child->GetHeight();
            int natW = curW;
            int natH = curH;
            const auto it = _sizeRecords.find(child);
            if (it != _sizeRecords.end() && curW == it->second.appliedW && curH == it->second.appliedH) {
                natW = it->second.naturalW;
                natH = it->second.naturalH;
            }
            targets.push_back(child);
            inputs.push_back(InkingLayoutItemInput{
                static_cast<float>(natW), static_cast<float>(natH), child->GetLayoutItemMode()});
            naturalWs.push_back(natW);
            naturalHs.push_back(natH);
        }

        const std::vector<InkingLayoutItemOutput> outputs =
            inking_layout::Solve(_spec, pw, ph, inputs);
        ++_solveCount;

        std::unordered_map<const InkingWidget*, SizeRecord> updatedRecords;
        updatedRecords.reserve(targets.size());

        for (std::size_t i = 0; i < outputs.size(); ++i) {
            InkingWidget* child = targets[i];
            // 前面孩子的写回若触发用户钩子导致后续孩子被摘除/析构，只在仍挂在 _owner 下时才写回；
            // std::find 只比较指针值不解引用，指针已死也安全。
            const auto& live = _owner->GetChildren();
            if (std::find(live.begin(), live.end(), child) == live.end()) {
                continue;
            }

            const InkingLayoutItemOutput& rect = outputs[i];
            // 先尺寸后位置：锚点比例换算要用最终写回的尺寸，selfAnchor 也取最新值。
            child->Resize(rect.width, rect.height);
            const InkingAnchorPoint self = child->GetSelfAnchor();
            const float traceX = (static_cast<float>(rect.x)
                                  + self.x * static_cast<float>(rect.width))
                / static_cast<float>(pw);
            const float traceY = (static_cast<float>(rect.y)
                                  + self.y * static_cast<float>(rect.height))
                / static_cast<float>(ph);
            // 改锚点定位（公开 setter 自带幂等与命中/重绘脏），绝不触碰 offsetX/offsetY。
            child->ChangeTraceAnchor(InkingAnchorPoint{traceX, traceY});

            updatedRecords.emplace(child, SizeRecord{naturalWs[i], naturalHs[i], rect.width, rect.height});
        }

        _sizeRecords = std::move(updatedRecords);
    }

    // 走到这里 = 本次求解实际写回了至少一个输出（0 尺寸空转在上面已提前返回）。
    // guard 已析构（_applying 恢复 false）：订阅者内改子节点尺寸/规格能正常置脏，交给同一
    // Flush 的后续趟收敛（趟数有上限，不会无限循环）。
    layoutDoneEvent.Emit();
    return true;
}
