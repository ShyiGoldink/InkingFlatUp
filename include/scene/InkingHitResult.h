#pragma once

enum class InkingHitKind {
    Miss = 0,
    Block,
    PassThrough,
};

class InkingWidget;

struct InkingHitResult {
    InkingHitKind kind = InkingHitKind::Miss;
    InkingWidget* target = nullptr;
    bool IsHit() const noexcept { return kind != InkingHitKind::Miss && target != nullptr; }
};
