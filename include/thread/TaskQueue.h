#pragma once

#include <any>
#include <chrono>
#include <map>
#include <memory>
#include <mutex>

#include <dataStruct/TaskStruct.h>

class InkingThreadPool;

// 基于 InkingThreadPool 的按到期时刻排序任务队列；单例定义在 .cpp 保证进程一份
class InkingTaskQueue {
public:
    // 懒加载线程安全单例（定义在 src/thread/TaskQueue.cpp，不在头内 inline）
    static InkingTaskQueue& instance();

    InkingTaskQueue(const InkingTaskQueue&) = delete;
    InkingTaskQueue& operator=(const InkingTaskQueue&) = delete;
    InkingTaskQueue(InkingTaskQueue&&) = delete;
    InkingTaskQueue& operator=(InkingTaskQueue&&) = delete;

    // 添加立即任务（线程安全）
    void addTask(InkingTask<std::any> task);

    // 添加延迟任务（线程安全），delay 之后才到期可执行
    void addTask(InkingTask<std::any> task, std::chrono::milliseconds delay);

    // 队列是否为空（含未到期延迟任务）
    bool isEmpty() const;

    // 队列里是否有已经到期的任务
    bool hasDueTask() const;

    // 距离最近一个任务到期还有多久，队列为空时返回兜底值
    std::chrono::milliseconds timeUntilNextDue() const;

    // 取出一个已到期任务并在锁外执行
    void executeTask();

private:
    InkingTaskQueue();
    ~InkingTaskQueue();

    using Clock = std::chrono::steady_clock;

    std::unique_ptr<InkingThreadPool> _threadLoop;
    std::multimap<Clock::time_point, std::unique_ptr<InkingTask<std::any>>> _queue;
    mutable std::mutex _mutex;
};
