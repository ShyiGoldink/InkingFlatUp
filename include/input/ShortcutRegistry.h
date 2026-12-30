#pragma once

//快捷键与回调的全局绑定表，进程内单例

#include <input/Shortcut.h>

#include <functional>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class InkingKeyboardInput;
class InkingWindow;

class InkingShortcutRegistry {
public:
    using Action = std::function<void()>;
    using Id = std::uint64_t;

    static InkingShortcutRegistry& Instance() noexcept {
        static InkingShortcutRegistry* inst = new InkingShortcutRegistry();
        return *inst;
    }
    InkingShortcutRegistry(const InkingShortcutRegistry&) = delete;
    InkingShortcutRegistry& operator=(const InkingShortcutRegistry&) = delete;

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
    //退订全部快捷键，仅供自检复位或显式全清使用
    void Clear() noexcept { _entries.clear(); }

private:
    friend class InkingWindow;

    InkingShortcutRegistry() = default;
    //每帧检查并触发快捷键，仅限窗口主循环调用
    std::size_t Dispatch(InkingKeyboardInput& input);

    struct Entry {
        Id id = 0;
        InkingShortcut shortcut{};
        Action action{};
        std::string label{};
    };
    std::vector<Entry> _entries{};
    Id _nextId = 1;
};
