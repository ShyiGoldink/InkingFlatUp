#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// 默认管家线程数量
inline constexpr std::size_t InkingDefaultThreadCount = 4;

// 受限线程池：通过 init 注入 predicate / execute / waitHint，认识任务的是 InkingTaskQueue
class InkingThreadPool {
public:
    InkingThreadPool() = default;
    ~InkingThreadPool();

    InkingThreadPool(const InkingThreadPool&) = delete;
    InkingThreadPool& operator=(const InkingThreadPool&) = delete;
    InkingThreadPool(InkingThreadPool&&) = delete;
    InkingThreadPool& operator=(InkingThreadPool&&) = delete;

    // 初始化并启动管家线程；重复调用忽略，threadCount 为 0 用默认值
    void init(std::function<bool()> predicate,
              std::function<void()> execute,
              std::function<std::chrono::milliseconds()> waitHint = {},
              std::size_t threadCount = InkingDefaultThreadCount);

    // 请求退出并唤醒全部管家线程；真正的 join 在析构/release 里做
    void quit();

    // 唤醒一个正在等待的管家线程
    void wake();

    // 唤醒全部管家线程
    void wakeAll();

    // 线程池是否正在运行
    bool isRunning() const noexcept;

private:
    void release();
    void butler();
    void executeGuarded();

    std::vector<std::unique_ptr<std::thread>> _threads;
    mutable std::mutex _mutex;
    std::condition_variable _cv;
    std::function<bool()> _predicateCallback;
    std::function<void()> _executeCallback;
    std::function<std::chrono::milliseconds()> _waitHintCallback;
    std::atomic<bool> _isQuit{false};
    std::atomic<bool> _isRunning{false};
};
