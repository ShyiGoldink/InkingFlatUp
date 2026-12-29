#include <thread/ThreadPool.h>

#include <cstdio>
#include <exception>
#include <string>
#include <utility>

InkingThreadPool::~InkingThreadPool() {
    release();
}

void InkingThreadPool::init(std::function<bool()> predicate,
                      std::function<void()> execute,
                      std::function<std::chrono::milliseconds()> waitHint,
                      std::size_t threadCount) {
    if (!_threads.empty()) {
        std::fprintf(stderr, "[InkingThreadPool] 线程池已经初始化过，忽略这次重复初始化\n");
        return;
    }

    if (threadCount == 0) {
        threadCount = InkingDefaultThreadCount;
    }

    if (predicate) {
        _predicateCallback = std::move(predicate);
    }
    if (execute) {
        _executeCallback = std::move(execute);
    }
    if (waitHint) {
        _waitHintCallback = std::move(waitHint);
    }

    _isQuit = false;
    _threads.reserve(threadCount);
    for (std::size_t i = 0; i < threadCount; ++i) {
        _threads.push_back(std::make_unique<std::thread>(&InkingThreadPool::butler, this));
    }
    _isRunning = true;

    std::fprintf(stderr, "[InkingThreadPool] 线程池创建完成，管家线程数=%zu\n", threadCount);
}

void InkingThreadPool::butler() {
    if (!_predicateCallback || !_executeCallback) {
        std::fprintf(stderr, "[InkingThreadPool] 未成功传入谓词函数或执行函数，管家线程退出\n");
        return;
    }
    if (_isQuit) {
        return;
    }

    while (true) {
        std::unique_lock<std::mutex> lock(_mutex);
        if (_isQuit) {
            break;
        }

        if (_predicateCallback()) {
            lock.unlock();
            executeGuarded();
            continue;
        }

        if (_waitHintCallback) {
            const auto hint = _waitHintCallback();
            if (hint <= std::chrono::milliseconds::zero()) {
                continue;
            }
            _cv.wait_for(lock, hint);
        } else {
            _cv.wait(lock);
        }
    }
}

void InkingThreadPool::quit() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
        _isQuit = true;
    }
    _isRunning = false;
    _cv.notify_all();
}

void InkingThreadPool::wake() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
    }
    _cv.notify_one();
}

void InkingThreadPool::wakeAll() {
    {
        std::lock_guard<std::mutex> lock(_mutex);
    }
    _cv.notify_all();
}

bool InkingThreadPool::isRunning() const noexcept {
    return _isRunning.load();
}

void InkingThreadPool::executeGuarded() {
    try {
        _executeCallback();
    } catch (const std::exception& exception) {
        std::fprintf(stderr, "[InkingThreadPool] 管家线程执行任务抛出异常：%s\n",
                     exception.what());
    } catch (...) {
        std::fprintf(stderr, "[InkingThreadPool] 管家线程执行任务抛出未知异常\n");
    }
}

void InkingThreadPool::release() {
    quit();
    for (auto& thread : _threads) {
        if (thread && thread->joinable()) {
            thread->join();
        }
    }
    _threads.clear();
}
