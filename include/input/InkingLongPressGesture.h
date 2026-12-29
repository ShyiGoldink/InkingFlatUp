#pragma once

#include <input/PointerButton.h>

class InkingLongPressGesture {
public:
    void Configure(float thresholdSeconds, float slopDesignPx) noexcept {
        _thresholdSeconds = thresholdSeconds > 0.0f ? thresholdSeconds : 0.5f;
        _slopDesignPx = slopDesignPx > 0.0f ? slopDesignPx : 8.0f;
    }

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

    bool ConsumeTriggered() noexcept {
        const bool fired = _triggered;
        _triggered = false;
        return fired;
    }

    bool IsHeld() const noexcept { return _held; }

    void ReleaseHeld() noexcept { _held = false; }

    void Reset() noexcept {
        _resolved = false;
        _held = false;
        _seconds = 0.0f;
        _triggered = false;
    }

private:
    float _thresholdSeconds = 0.5f;
    float _slopDesignPx = 8.0f;
    float _seconds = 0.0f;
    bool _resolved = false;
    bool _held = false;
    bool _triggered = false;
};
