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
    // 默认构造，启动线程池在 init()
    InkingThreadPool() = default;
    // 析构时先 quit 并 join 全部管家线程
    ~InkingThreadPool();

    // 禁止拷贝和移动：管家线程回调持有本对象地址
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
    // 标记退出并 join 清理全部线程对象
    void release();
    // 管家线程主循环：锁内先看有没有活再决定干活还是睡
    void butler();
    // 执行一次注入的执行体并兜住异常，防止管家线程被 terminate
    void executeGuarded();

    // 管家线程对象列表
    std::vector<std::unique_ptr<std::thread>> _threads;
    // 保护条件变量与通知顺序的互斥锁
    mutable std::mutex _mutex;
    // 全池共用的条件变量
    std::condition_variable _cv;
    // 谓词回调：返回当前是否有到期的活
    std::function<bool()> _predicateCallback;
    // 执行体回调：有活时执行一次
    std::function<void()> _executeCallback;
    // 等待提示回调：没活时最多睡多久（给延迟任务超时醒用）
    std::function<std::chrono::milliseconds()> _waitHintCallback;
    // 退出标志
    std::atomic<bool> _isQuit{false};
    // 是否已启动且未退出
    std::atomic<bool> _isRunning{false};
};
