#pragma once

// 命中结果的三种裁决类型
enum class InkingHitKind {
    Miss = 0, // 没命中任何节点
    Block,    // 命中并拦截，不再向下穿透
    PassThrough, // 命中但让过，继续往下找 Block
};

class InkingWidget;

// 一次命中查询的结果：裁决类型 + 命中的目标节点
struct InkingHitResult {
    // 裁决类型，默认未命中
    InkingHitKind kind = InkingHitKind::Miss;
    // 命中的目标节点（非拥有指针），未命中为 nullptr
    InkingWidget* target = nullptr;
    // 是否确实命中了有效目标节点
    bool IsHit() const noexcept { return kind != InkingHitKind::Miss && target != nullptr; }
};
