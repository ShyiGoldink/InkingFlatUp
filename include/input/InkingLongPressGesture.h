#pragma once

#include <input/PointerButton.h>

// 触摸长按小状态机：只认触摸来源主键按住，到阈值转虚拟次键，滑超偏移放弃本次长按
class InkingLongPressGesture {
public:
    // 配置长按触发秒数阈值与候选期允许的最大位移（设计像素），非法值回退默认
    void Configure(float thresholdSeconds, float slopDesignPx) noexcept {
        _thresholdSeconds = thresholdSeconds > 0.0f ? thresholdSeconds : 0.5f;
        _slopDesignPx = slopDesignPx > 0.0f ? slopDesignPx : 8.0f;
    }

    // 每逻辑步喂入当前指针位置/按下/来源推进判定；非触摸或未按住立即复位
    void Step(bool primaryDown, float x, float y, float originX, float originY,
              InkingPointerSource source, float dtSeconds) noexcept {
        if (source != InkingPointerSource::Touch || !primaryDown) {
            Reset();
            return;
        }
        if (_resolved) {
            return;
        }
        _seconds += dtSeconds;
        const float dx = x - originX;
        const float dy = y - originY;
        if (dx * dx + dy * dy > _slopDesignPx * _slopDesignPx) {
            _resolved = true;
            return;
        }
        if (_seconds >= _thresholdSeconds) {
            _resolved = true;
            _held = true;
            _triggered = true;
        }
    }

    // 取走本次长按触发标志：返回 true 后清掉，第二次取返回 false
    bool ConsumeTriggered() noexcept {
        const bool fired = _triggered;
        _triggered = false;
        return fired;
    }

    // 虚拟次键是否正处于按住状态
    bool IsHeld() const noexcept { return _held; }

    // 松开虚拟次键按住标志（在虚拟次键抬起派发后调用）
    void ReleaseHeld() noexcept { _held = false; }

    // 整体复位计时、结论、按住与触发标志（手指抬起/离开时调用）
    void Reset() noexcept {
        _resolved = false;
        _held = false;
        _seconds = 0.0f;
        _triggered = false;
    }

private:
    // 长按触发阈值（秒）
    float _thresholdSeconds = 0.5f;
    // 候选期允许的最大位移（设计像素）
    float _slopDesignPx = 8.0f;
    // 本次已连续按住的累计秒数
    float _seconds = 0.0f;
    // 本次按下是否已有结论（已触发或已滑超偏移），有结论后不再累计
    bool _resolved = false;
    // 虚拟次键按住标志
    bool _held = false;
    // 待消费的一次触发标志
    bool _triggered = false;
};
