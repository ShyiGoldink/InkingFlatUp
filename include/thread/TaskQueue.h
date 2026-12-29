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

    // 禁止拷贝与移动：进程级唯一队列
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
    // 私有构造：自动创建并启动内置线程池
    InkingTaskQueue();
    // 私有析构：仅在实际销毁单例时走停止 + join
    ~InkingTaskQueue();

    // 单调时钟，避免系统时间回拨影响延迟任务到期判断
    using Clock = std::chrono::steady_clock;

    // 驱动本队列的管家线程池
    std::unique_ptr<InkingThreadPool> _threadLoop;
    // 按到期时刻排序的任务表，同时刻保持插入先后顺序
    std::multimap<Clock::time_point, std::unique_ptr<InkingTask<std::any>>> _queue;
    // 保护任务队列的互斥锁
    mutable std::mutex _mutex;
};
