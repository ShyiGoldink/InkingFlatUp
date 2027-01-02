#pragma once

// 三态能力：普通 / 悬停 / 按下 的状态管理与钩子入口
//
// 状态（_hovered/_pressed/_state）由本类持有并推进；外观由派生类自己管：
// 重写 onStateNormal / onStateHover / onStatePressed 三个钩子即可。
// 钩子只在状态真正变化时调用，调时 GetState() 已是新状态，且一次只调目标态那一个。
// 不要在钩子里回手调 SetHovered/SetPressed（那是指针输入入口，由场景驱动）。

#include <cstdint>

// 三态的顺序即优先级：按下 > 悬停 > 普通
enum class InkingThreeState : std::uint8_t {
    Normal = 0,  // 普通
    Hover,       // 悬停
    Pressed,     // 按下
};

class InkingThreeStateAble {
public:
    virtual ~InkingThreeStateAble() = default;

    // 设置指针是否悬停，返回状态是否改变
    bool SetHovered(bool hovered) noexcept;
    // 设置指针是否按下，返回状态是否改变
    bool SetPressed(bool pressed) noexcept;
    // 当前状态（按下 > 悬停 > 普通）
    InkingThreeState GetState() const noexcept { return _state; }
    // 指针是否处于悬停（按下期间旧悬停标记可能仍为 true）
    bool IsHovered() const noexcept { return _hovered; }
    // 指针是否按下
    bool IsPressed() const noexcept { return _pressed; }

protected:
    // 状态变化后的内部过渡点：在三个状态钩子之前调用，
    // 供具体组件做快照/标脏等内部事务，业务派生不要覆写。
    virtual void onStateTransition() noexcept {}
    // 状态钩子：恢复默认态（离开悬停 / 松开 / 捕获中止）
    virtual void onStateNormal() {}
    // 状态钩子：进入悬停
    virtual void onStateHover() {}
    // 状态钩子：进入按下
    virtual void onStatePressed() {}

private:
    bool UpdateStateFromInput() noexcept;

    bool _hovered = false;
    bool _pressed = false;
    InkingThreeState _state = InkingThreeState::Normal;
};

inline bool InkingThreeStateAble::SetHovered(bool hovered) noexcept {
    if (_hovered == hovered) {
        return false;
    }
    _hovered = hovered;
    return UpdateStateFromInput();
}

inline bool InkingThreeStateAble::SetPressed(bool pressed) noexcept {
    if (_pressed == pressed) {
        return false;
    }
    _pressed = pressed;
    return UpdateStateFromInput();
}

inline bool InkingThreeStateAble::UpdateStateFromInput() noexcept {
    const InkingThreeState next = _pressed ? InkingThreeState::Pressed
        : (_hovered ? InkingThreeState::Hover : InkingThreeState::Normal);
    if (next == _state) {
        return false;
    }
    _state = next;
    onStateTransition();
    switch (next) {
        case InkingThreeState::Hover:
            onStateHover();
            break;
        case InkingThreeState::Pressed:
            onStatePressed();
            break;
        case InkingThreeState::Normal:
        default:
            onStateNormal();
            break;
    }
    return true;
}
