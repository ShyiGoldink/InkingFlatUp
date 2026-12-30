#include <timeline/Timeline.h>

#include <algorithm>
#include <cmath>

namespace {

constexpr int kMaxStepsPerFrame = 1000;

}

InkingTimeline::InkingTimeline(double logicIntervalSeconds, double maxCatchUpSeconds)
    : _logicInterval(logicIntervalSeconds > 0.0 ? logicIntervalSeconds
                                                : 1.0 / 50.0),
      _maxCatchUp(maxCatchUpSeconds > 0.0 ? maxCatchUpSeconds : 0.25) {}

void InkingTimeline::Advance(double deltaSeconds) {

    if (deltaSeconds <= 0.0) {
        deltaSeconds = 0.0;
    }

    if (deltaSeconds > _maxCatchUp) {
        deltaSeconds = _maxCatchUp;
        ++_catchUpDrops;
    }

    _lastDelta = deltaSeconds;

    _logicAccumulator += deltaSeconds;

    _lastLogicSteps = 0;
    while (_logicAccumulator >= _logicInterval) {

        if (_logicCallback) {
            _logicCallback(_logicInterval);
        }
        _logicAccumulator -= _logicInterval;
        ++_logicStepCount;
        ++_lastLogicSteps;

        if (_lastLogicSteps > kMaxStepsPerFrame) {
            ++_catchUpDrops;
            break;
        }
    }

    if (_frameCallback) {
        _frameCallback(deltaSeconds);
    }

    for (std::size_t i = 0; i < _subscribers.size(); ++i) {
        const Handle handle = _subscribers[i].handle;
        if (handle == 0) {
            continue;
        }

        Subscriber& subscriber = _subscribers[i];
        subscriber.accumulator += deltaSeconds;

        int dispatched = 0;
        while (subscriber.accumulator >= subscriber.interval) {

            if (subscriber.callback) {
                subscriber.callback(subscriber.interval);
            }
            subscriber.accumulator -= subscriber.interval;
            ++dispatched;

            if (i >= _subscribers.size() || _subscribers[i].handle != handle) {
                break;
            }
            if (dispatched > 1000) {
                break;
            }
        }

        if (i < _subscribers.size() && _subscribers[i].handle == handle
            && _subscribers[i].accumulator > _maxCatchUp) {
            _subscribers[i].accumulator =
                std::fmod(_subscribers[i].accumulator, _subscribers[i].interval);
            ++_catchUpDrops;
        }
    }
}

InkingTimeline::Handle InkingTimeline::Subscribe(double intervalSeconds,
                                     SampleCallback callback) {
    if (intervalSeconds <= 0.0 || !callback) {
        return 0;
    }

    const auto tombstone = std::remove_if(
        _subscribers.begin(), _subscribers.end(),
        [](const Subscriber& subscriber) { return subscriber.handle == 0; });
    _subscribers.erase(tombstone, _subscribers.end());

    Subscriber subscriber;
    subscriber.handle = _nextHandle++;
    subscriber.interval = intervalSeconds;
    subscriber.callback = std::move(callback);
    _subscribers.push_back(std::move(subscriber));
    return _subscribers.back().handle;
}

bool InkingTimeline::Unsubscribe(Handle handle) {
    if (handle == 0) {
        return false;
    }

    const auto it = std::find_if(_subscribers.begin(), _subscribers.end(),
                                 [handle](const Subscriber& subscriber) {
                                     return subscriber.handle == handle;
                                 });
    if (it == _subscribers.end()) {
        return false;
    }

    it->handle = 0;
    it->callback = nullptr;
    return true;
}

std::size_t InkingTimeline::SubscriberCount() const noexcept {
    return static_cast<std::size_t>(
        std::count_if(_subscribers.begin(), _subscribers.end(),
                      [](const Subscriber& subscriber) {
                          return subscriber.handle != 0;
                      }));
}

void InkingTimeline::SetLogicCallback(LogicCallback callback) {
    _logicCallback = std::move(callback);
}

double InkingTimeline::GetLogicInterval() const noexcept {
    return _logicInterval;
}

void InkingTimeline::SetFrameCallback(FrameCallback callback) {
    _frameCallback = std::move(callback);
}

std::uint64_t InkingTimeline::GetLogicStepCount() const noexcept {
    return _logicStepCount;
}

int InkingTimeline::GetLastLogicSteps() const noexcept {
    return _lastLogicSteps;
}

double InkingTimeline::GetLastDelta() const noexcept {
    return _lastDelta;
}

double InkingTimeline::GetLogicAccumulator() const noexcept {
    return _logicAccumulator;
}

std::uint64_t InkingTimeline::GetCatchUpDropCount() const noexcept {
    return _catchUpDrops;
}
