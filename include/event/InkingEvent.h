#pragma once

/*
通用事件槽
*/

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

/*
 一个基于模板的可订阅事件槽
 实例化Event的成员通过将Event公开的手段让其它成员可以订阅或者退订事件
*/

template <typename... Args>
class InkingEvent {
public:
    //回调类型，参数就是事件声明的那些。
    using Handler = std::function<void(Args...)>;
    //订阅令牌，在注销时需要使用
    using Token = std::uint64_t;

    InkingEvent() = default;

    //事件槽不可移动，不可拷贝
    InkingEvent(const InkingEvent&) = delete;
    InkingEvent& operator=(const InkingEvent&) = delete;
    //订阅事件，不去重。返回令牌，需要订阅方自行储存用于退订
    Token Subscribe(Handler handler) {
        if (!handler) {
            return 0;
        }
        const Token token = _nextToken++;
        _slots.push_back(Slot{token, std::move(handler)});
        return token;
    }
    //基于令牌退订，退订成功后返回true
    bool Unsubscribe(Token token) noexcept {
        if (token == 0) {
            return false;
        }
        for (auto it = _slots.begin(); it != _slots.end(); ++it) {
            if (it->token == token) {
                _slots.erase(it);
                return true;
            }
        }
        return false;
    }
    //返回是否还有订阅者
    bool HasSubscribers() const noexcept { return !_slots.empty(); }
    //返回订阅者的数量
    std::size_t SubscriberCount() const noexcept { return _slots.size(); }
    //退订全部事件
    void Clear() noexcept { _slots.clear(); }
    //发送信号，触发全部的事件
    void Emit(Args... args) {
        if (_slots.empty()) {
            return;
        }
        std::vector<Handler> snapshot;
        snapshot.reserve(_slots.size());
        for (const Slot& slot : _slots) {
            snapshot.push_back(slot.handler);
        }
        for (const Handler& handler : snapshot) {
            if (handler) {
                handler(args...);
            }
        }
    }

private:

    //一个订阅内容
    struct Slot {
        Token token = 0;
        Handler handler{};
    };
    //全部订阅内容
    std::vector<Slot> _slots{};
    Token _nextToken = 1;
};

