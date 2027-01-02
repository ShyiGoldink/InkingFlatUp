#pragma once

//纯粹的布局算法组件，只对子组件有效

#include <dataStruct/InkingLayout.h>
#include <event/InkingEvent.h>

#include <cstdint>
#include <unordered_map>

class InkingWidget;

class InkingLayout {
public:
    //参数聚合版本构造
    InkingLayout(InkingWidget& owner, const InkingLayoutSpec& spec);
    //参数展开版本构造
    InkingLayout(InkingWidget& owner, int horizontalCount, int verticalCount,
                 InkingLayoutMode mode, InkingLayoutFillMode fillMode,
                 float horizontalGap, float verticalGap);
    ~InkingLayout();

    InkingLayout(const InkingLayout&) = delete;
    InkingLayout& operator=(const InkingLayout&) = delete;
    InkingLayout(InkingLayout&&) = delete;
    InkingLayout& operator=(InkingLayout&&) = delete;

    //返回布局的持有者
    InkingWidget* GetOwner() const noexcept { return _owner; }
    //返回布局的格式
    const InkingLayoutSpec& GetSpec() const noexcept { return _spec; }
    //修改配置并标脏
    void SetSpec(const InkingLayoutSpec& spec) noexcept;
    //是否标脏
    bool IsDirty() const noexcept { return _dirty; }
    //标脏
    void MarkDirty() noexcept { _dirty = true; }
    // 若脏则排一次本层直接子节点；返回是否执行了一次求解。幂等：结果不变不写回、不重复标重绘/命中脏。
    // 实际写回完成后通知 owner 的 onLayoutDone（容器尺寸为 0 的空转求解不通知）。
    bool FlushIfDirty();
    // 强制重排一次
    void FlushNow() { MarkDirty(); FlushIfDirty(); }
    // 累计执行求解器的次数，自检用
    std::uint64_t GetSolveCount() const noexcept { return _solveCount; }

    // 布局实际写回完成事件（容器宽高 ≤ 0 的空转求解不触发）。输出与上次相同时仍走完整
    // 写回路径、仍触发，只是写回幂等不标脏。订阅者内改子节点尺寸/规格会重新置脏，由同一
    // Flush 的后续趟收敛（趟数有上限）；不要在订阅者内同步调 FlushNow/SetSpec 造成重入。
    InkingEvent<> layoutDoneEvent;

private:
    // 记录自然尺寸与上次布局写回尺寸，防止把上次拉宽/压缩后的尺寸误当自然尺寸喂回求解器造成历史漂移。
    struct SizeRecord {
        int naturalW = 0;
        int naturalH = 0;
        int appliedW = -1;
        int appliedH = -1;
    };
    //回调函数，用于InkingScene标脏
    void OnSourceDirty(InkingWidget* source, bool sizeChanged) noexcept;
    //持有者
    InkingWidget* _owner = nullptr;
    //排布规则
    InkingLayoutSpec _spec{};
    //事件
    InkingEvent<InkingWidget*, bool>::Token _token = 0;
    //是否脏
    bool _dirty = true;
    //保护标志，防止自触发回路
    bool _applying = false;
    //累计执行求解器的次数
    std::uint64_t _solveCount = 0;
    //子节点自然尺寸记录表
    std::unordered_map<const InkingWidget*, SizeRecord> _sizeRecords{};
};
