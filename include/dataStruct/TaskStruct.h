#pragma once

#include <functional>
#include <memory>
#include <utility>
#include <vector>

// 任务节点：deps 依赖任务 / next 后继任务 / action 动作；execute 按左→中→右执行
template <typename T>
struct InkingTask {
    // 执行动作：入参是上游传来的值序列，返回本节点的结果
    using Action = std::function<T(const std::vector<T>&)>;

    // 本节点执行的动作（可为空，空则透传入参）
    Action action;
    // 依赖任务列表（左侧，先执行，各自结果按顺序进入 action 入参）
    std::vector<std::unique_ptr<InkingTask>> deps;
    // 后继任务（右侧，最多一个，把本节点结果传给它继续执行）
    std::unique_ptr<InkingTask> next;

    // 添加一个依赖：该依赖的返回值会成为本节点 action 的入参之一
    InkingTask& dependOn(Action fn) {
        return dependOn(std::vector<Action>{std::move(fn)});
    }

    // 添加多个依赖：按传入顺序，各自的返回值依次进入本节点 action 的参数
    InkingTask& dependOn(std::vector<Action> fns) {
        for (auto& fn : fns) {
            auto dep = std::make_unique<InkingTask>();
            dep->action = std::move(fn);
            deps.push_back(std::move(dep));
        }
        return *this;
    }

    // 追加一个后继：本节点执行完后，把结果作为后继 action 的唯一入参
    InkingTask& then(Action fn) {
        return then(std::vector<Action>{std::move(fn)});
    }

    // 追加多个后继：按传入顺序串成一条链，前一个的输出进入后一个的入参
    InkingTask& then(std::vector<Action> fns) {
        InkingTask* tail = this;
        while (tail->next) {
            tail = tail->next.get();
        }

        for (auto& fn : fns) {
            auto step = std::make_unique<InkingTask>();
            step->action = std::move(fn);
            tail->next = std::move(step);
            tail = tail->next.get();
        }
        return *this;
    }

    // 执行本节点：无依赖时把 input 作为唯一入参，有依赖时聚合各依赖结果
    T execute(const T& input) {
        std::vector<T> params;
        if (deps.empty()) {
            params.push_back(input);
        } else {
            params.reserve(deps.size());
            for (auto& dep : deps) {
                params.push_back(dep->execute(input));
            }
        }

        // 没有 action 的节点视为透传，原样传递 input
        T result = action ? action(params) : input;

        if (next) {
            result = next->execute(result);
        }
        return result;
    }
};
