#pragma once

#include <cstdint>
#include <functional>
#include <vector>

class InkingTimeline {
public:

    using Handle = std::uint64_t;

    using SampleCallback = std::function<void(double stepSeconds)>;

    using LogicCallback = std::function<void(double fixedStepSeconds)>;

    using FrameCallback = std::function<void(double deltaSeconds)>;

    explicit InkingTimeline(double logicIntervalSeconds = 1.0 / 50.0,
                      double maxCatchUpSeconds = 0.25);

    void Advance(double deltaSeconds);

    Handle Subscribe(double intervalSeconds, SampleCallback callback);

    bool Unsubscribe(Handle handle);

    std::size_t SubscriberCount() const noexcept;

    void SetLogicCallback(LogicCallback callback);

    double GetLogicInterval() const noexcept;

    void SetFrameCallback(FrameCallback callback);

    std::uint64_t GetLogicStepCount() const noexcept;

    int GetLastLogicSteps() const noexcept;

    double GetLastDelta() const noexcept;

    double GetLogicAccumulator() const noexcept;

    std::uint64_t GetCatchUpDropCount() const noexcept;

private:
    struct Subscriber {
        Handle handle = 0;
        double interval = 0.0;
        double accumulator = 0.0;
        SampleCallback callback;
    };

    double _logicInterval = 1.0 / 50.0;
    double _maxCatchUp = 0.25;

    double _logicAccumulator = 0.0;
    LogicCallback _logicCallback;

    FrameCallback _frameCallback;

    std::vector<Subscriber> _subscribers;
    Handle _nextHandle = 1;

    std::uint64_t _logicStepCount = 0;
    int _lastLogicSteps = 0;
    double _lastDelta = 0.0;
    std::uint64_t _catchUpDrops = 0;
};
