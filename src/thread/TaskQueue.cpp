#include <thread/TaskQueue.h>

#include <thread/ThreadPool.h>

#include <cstdio>
#include <exception>
#include <string>
#include <utility>

namespace {

constexpr auto kIdleWait = std::chrono::hours(1);

}

InkingTaskQueue& InkingTaskQueue::instance() {
    // 故意不析构，防进程退出时线程与加载器锁死锁
    static InkingTaskQueue* inst = new InkingTaskQueue();
    return *inst;
}

InkingTaskQueue::InkingTaskQueue() {
    _threadLoop = std::make_unique<InkingThreadPool>();
    _threadLoop->init(
        [this]() { return hasDueTask(); },
        [this]() { executeTask(); },
        [this]() { return timeUntilNextDue(); });
}

InkingTaskQueue::~InkingTaskQueue() {
    if (!_threadLoop) {
        return;
    }
    _threadLoop->quit();
    _threadLoop.reset();
}

void InkingTaskQueue::addTask(InkingTask<std::any> task) {
    addTask(std::move(task), std::chrono::milliseconds(0));
}

void InkingTaskQueue::addTask(InkingTask<std::any> task, std::chrono::milliseconds delay) {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _queue.emplace(Clock::now() + delay,
                       std::make_unique<InkingTask<std::any>>(std::move(task)));
    }
    _threadLoop->wake();
}

bool InkingTaskQueue::isEmpty() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return _queue.empty();
}

bool InkingTaskQueue::hasDueTask() const {
    std::lock_guard<std::mutex> lock(_mutex);
    return !_queue.empty() && _queue.begin()->first <= Clock::now();
}

std::chrono::milliseconds InkingTaskQueue::timeUntilNextDue() const {
    std::lock_guard<std::mutex> lock(_mutex);
    if (_queue.empty()) {
        return kIdleWait;
    }

    const auto now = Clock::now();
    const auto due = _queue.begin()->first;
    if (due <= now) {
        return std::chrono::milliseconds(0);
    }
    return std::chrono::duration_cast<std::chrono::milliseconds>(due - now);
}

void InkingTaskQueue::executeTask() {
    std::unique_ptr<InkingTask<std::any>> task;
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (_queue.empty()) {
            return;
        }
        auto earliest = _queue.begin();
        if (earliest->first > Clock::now()) {
            return;
        }
        task = std::move(earliest->second);
        _queue.erase(earliest);
    }

    try {
        task->execute(std::any{});
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "[InkingTaskQueue] 任务执行抛出异常：%s\n",
                     exception.what());
    } catch (...) {
        std::fprintf(stderr, "[InkingTaskQueue] 任务执行抛出未知异常\n");
    }
}
