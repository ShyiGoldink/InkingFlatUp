#pragma once

/*
快捷键绑定表
在InkingWindow中，是一张全局使用的快捷键表单
*/

#include <input/Shortcut.h>

#include <functional>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class InkingKeyboardInput;

//快捷键与回调的绑定表
class InkingShortcutRegistry {
public:
    using Action = std::function<void()>;

    //绑定Id，0不能为合法Id
    using Id = std::uint64_t;
    //绑定一个快捷键
    Id Bind(const InkingShortcut& shortcut, Action action, std::string label = {});
    //按 id 退订，返回是否退订成功
    bool Unbind(Id id);
    //此快捷键组合是否被占
    bool IsTaken(const InkingShortcut& shortcut) const noexcept;
    //被占用快捷键组合的id
    Id Find(const InkingShortcut& shortcut) const noexcept;
    //现在绑了多少快捷键
    std::size_t Count() const noexcept { return _entries.size(); }
    //某个id的介绍
    std::string GetLabel(Id id) const;
    //每帧遍历一次按键事件，命中执行快捷键输入，返回触发快捷键的次数
    std::size_t Dispatch(InkingKeyboardInput& input);
    //退订全部快捷键
    void Clear() noexcept { _entries.clear(); }

private:
    struct Entry {
        Id id = 0;
        InkingShortcut shortcut{};
        Action action{};
        std::string label{};
    };
    //快捷键列表
    std::vector<Entry> _entries{};
    //只增不减：退订过的 id 不会被复用
    Id _nextId = 1;
};

