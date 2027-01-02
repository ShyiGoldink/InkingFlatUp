#include <render/InkingRendererCleanup.h>

#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace inking_detail {

namespace {

std::mutex& TableMutex() {
    static std::mutex mutex;
    return mutex;
}

std::unordered_map<const void*, RendererCleanupCallback>& CallbackTable() {
    static std::unordered_map<const void*, RendererCleanupCallback> table;
    return table;
}

}  // namespace

void RegisterRendererCleanup(const void* key, RendererCleanupCallback callback) {
    std::lock_guard<std::mutex> lock(TableMutex());
    CallbackTable()[key] = std::move(callback);
}

void UnregisterRendererCleanup(const void* key) {
    std::lock_guard<std::mutex> lock(TableMutex());
    CallbackTable().erase(key);
}

void NotifyRendererDestroying(SDL_Renderer* renderer) {
    std::vector<RendererCleanupCallback> snapshot;
    {
        std::lock_guard<std::mutex> lock(TableMutex());
        const std::unordered_map<const void*, RendererCleanupCallback>& table =
            CallbackTable();
        snapshot.reserve(table.size());
        for (const auto& pair : table) {
            snapshot.push_back(pair.second);
        }
    }
    for (RendererCleanupCallback& callback : snapshot) {
        if (callback) {
            callback(renderer);
        }
    }
}

}  // namespace inking_detail
