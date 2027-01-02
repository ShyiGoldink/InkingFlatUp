#include <input/ShortcutRegistry.h>

#include <input/KeyboardInput.h>

#include <utility>
#include <cstdio>

InkingShortcutRegistry& InkingShortcutRegistry::Instance() noexcept {
    static InkingShortcutRegistry* inst = new InkingShortcutRegistry();
    return *inst;
}

InkingShortcutRegistry::Id InkingShortcutRegistry::Bind(const InkingShortcut& shortcut,
                                            Action action, std::string label) {
    if (shortcut.Empty() || !action) {
        return 0;
    }
    if (const Id existing = Find(shortcut); existing != 0) {
        const std::string existingLabel = GetLabel(existing);
        std::fprintf(stderr,
                     "[InkingShortcut] 快捷键 %s 已被占用（%s），本次绑定被拒绝：%s\n",
                     shortcut.ToString().c_str(),
                     existingLabel.empty() ? "<未命名>" : existingLabel.c_str(),
                     label.empty() ? "<未命名>" : label.c_str());
        return 0;
    }

    Entry entry;
    entry.id = _nextId++;
    entry.shortcut = shortcut;
    entry.action = std::move(action);
    entry.label = std::move(label);
    _entries.push_back(std::move(entry));
    return _entries.back().id;
}

bool InkingShortcutRegistry::Unbind(Id id) {
    if (id == 0) {
        return false;
    }
    for (auto it = _entries.begin(); it != _entries.end(); ++it) {
        if (it->id == id) {
            _entries.erase(it);
            return true;
        }
    }
    return false;
}

bool InkingShortcutRegistry::IsTaken(const InkingShortcut& shortcut) const noexcept {
    return Find(shortcut) != 0;
}

InkingShortcutRegistry::Id InkingShortcutRegistry::Find(const InkingShortcut& shortcut)
    const noexcept {
    if (shortcut.Empty()) {
        return 0;
    }
    for (const Entry& entry : _entries) {
        if (entry.shortcut == shortcut) {
            return entry.id;
        }
    }
    return 0;
}

std::string InkingShortcutRegistry::GetLabel(Id id) const {
    for (const Entry& entry : _entries) {
        if (entry.id == id) {
            return entry.label;
        }
    }
    return {};
}

std::size_t InkingShortcutRegistry::Dispatch(InkingKeyboardInput& input) {
    if (_entries.empty()) {
        return 0;
    }

    const std::vector<InkingKeyInputEvent>& events = input.GetFrameEvents();
    std::vector<std::size_t> consumed;
    std::vector<Action> fired;

    for (std::size_t index = 0; index < events.size(); ++index) {
        const InkingKeyInputEvent& event = events[index];
        if (event.kind != InkingKeyInputEvent::Kind::Down) {
            continue;
        }
        for (const Entry& entry : _entries) {
            if (entry.shortcut.Matches(event.key)) {
                consumed.push_back(index);
                // 回调可能修改绑定表，先拷一份再执行。
                fired.push_back(entry.action);
                break;
            }
        }
    }

    if (fired.empty()) {
        return 0;
    }

    // 先消费事件再执行回调，避免回调中改动事件表导致遍历失效。
    for (auto it = consumed.rbegin(); it != consumed.rend(); ++it) {
        input.ConsumeFrameEvent(*it);
    }
    for (const Action& action : fired) {
        if (action) {
            action();
        }
    }
    return fired.size();
}
