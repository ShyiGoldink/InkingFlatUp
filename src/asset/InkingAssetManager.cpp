#include <asset/InkingAssetManager.h>

#include <InkingConfig.h>

#include <SDL3/SDL.h>

#include <cstdio>
#include <utility>

namespace {

void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingAssetManager] WARN %s\n", message.c_str());
}

void LogError(const std::string& message) {
    std::fprintf(stderr, "[InkingAssetManager] ERROR %s\n", message.c_str());
}

//反斜杠统一成正斜杠：SDL 在 Windows 上两种都吃，Linux 只认正斜杠
std::string NormalizeSeparators(std::string path) {
    for (char& c : path) {
        if (c == '\\') {
            c = '/';
        }
    }
    return path;
}

bool IsAbsolutePath(const std::string& path) {
    if (path.empty()) {
        return false;
    }
    if (path[0] == '/') {
        return true;
    }
    //Windows 盘符：C:/...
    return path.size() >= 2 && path[1] == ':';
}

//去掉结尾分隔符（根目录 "/" 保留一个）
std::string TrimTrailingSeparators(std::string path) {
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}

std::string JoinPath(const std::string& root, const std::string& name) {
    if (root.empty()) {
        return name;
    }
    if (name.empty()) {
        return root;
    }
    if (root.back() == '/') {
        return root + name;
    }
    return root + "/" + name;
}

//InkingConfig::AssetPath（相对 exe）→ 本机绝对路径
std::string ResolveAssetRoot() {
    std::string configured = NormalizeSeparators(InkingConfig::AssetPath());
    if (configured.empty()) {
        configured = "Asset";
    }
    if (IsAbsolutePath(configured)) {
        return TrimTrailingSeparators(configured);
    }
    const char* base = SDL_GetBasePath();
    if (base == nullptr) {
        LogWarn(std::string("SDL_GetBasePath 失败，资源根退回当前目录：") + SDL_GetError());
        return TrimTrailingSeparators(configured);
    }
    return TrimTrailingSeparators(JoinPath(NormalizeSeparators(base), configured));
}

}  // namespace

InkingAssetManager& InkingAssetManager::Instance() noexcept {
    static InkingAssetManager* inst = new InkingAssetManager();
    return *inst;
}

InkingAssetManager::InkingAssetManager() {
    init();
}

InkingAssetManager::~InkingAssetManager() = default;

void InkingAssetManager::init() {
    std::string root = ResolveAssetRoot();
    {
        std::lock_guard<std::mutex> guard(_mutex);
        _rootPath = std::move(root);
    }
    //注册表由 Golden 生成；不持锁调用，避免和 RegisterAsset 里的锁打架
    RegisterAllAssets();
}

void InkingAssetManager::RegisterAsset(InkingAssetEntry entry) {
    if (entry.assetId == 0) {
        LogWarn("忽略编号为 0 的资源（0 保留为无效）：" + entry.name);
        return;
    }
    std::string existingName;
    {
        std::lock_guard<std::mutex> guard(_mutex);
        const auto found = _assets.find(entry.assetId);
        if (found == _assets.end()) {
            _assets.emplace(entry.assetId, std::move(entry));
            return;
        }
        existingName = found->second.name;
    }
    //解锁后再打日志：LogWarn 不碰本类其他函数，但保持不在持锁期间做额外动作
    LogWarn("资源编号 " + std::to_string(entry.assetId)
            + " 已存在，拒绝覆盖：保留先注册的 \"" + existingName
            + "\"，忽略后注册的 \"" + entry.name + "\"");
}

std::string InkingAssetManager::GetResourceById(std::uint32_t id) const {
    std::lock_guard<std::mutex> guard(_mutex);
    const auto it = _assets.find(id);
    if (it == _assets.end() || it->second.name.empty()) {
        return {};
    }
    return JoinPath(_rootPath, NormalizeSeparators(it->second.name));
}

bool InkingAssetManager::GetAssetEntry(std::uint32_t id,
                                       InkingAssetEntry& out) const {
    std::lock_guard<std::mutex> guard(_mutex);
    const auto it = _assets.find(id);
    if (it == _assets.end()) {
        return false;
    }
    out = it->second;
    return true;
}

std::string InkingAssetManager::ResolveAssetPath(std::uint32_t id) const {
    return GetResourceById(id);
}

std::vector<std::uint8_t> InkingAssetManager::ReadAssetData(std::uint32_t id) {
    if (id == 0) {
        return {};
    }
    SDL_IOStream* stream = OpenAsset(id);
    if (stream == nullptr) {
        return {};
    }
    //closeio=true 无论成败都自动关流，这里不再手动 SDL_CloseIO
    std::size_t size = 0;
    void* raw = SDL_LoadFile_IO(stream, &size, /*closeio=*/true);
    if (raw == nullptr || size == 0) {
        if (raw != nullptr) {
            SDL_free(raw);
        }
        return {};
    }
    std::vector<std::uint8_t> bytes(static_cast<const std::uint8_t*>(raw),
                                    static_cast<const std::uint8_t*>(raw) + size);
    SDL_free(raw);
    return bytes;
}

SDL_IOStream* InkingAssetManager::OpenAsset(std::uint32_t id) {
    std::string path;
    bool isSubImage = false;
    {
        std::lock_guard<std::mutex> guard(_mutex);
        const auto it = _assets.find(id);
        if (it != _assets.end() && !it->second.name.empty()) {
            if (it->second.atlasAssetId != 0) {
                isSubImage = true;
            } else {
                path = JoinPath(_rootPath,
                                NormalizeSeparators(it->second.name));
            }
        }
    }
    if (isSubImage) {
        LogError("资源编号 " + std::to_string(id)
                 + " 是图集子图，图集子图请走图片资源接口，不直接读取独立文件流");
        return nullptr;
    }
    if (path.empty()) {
        LogError("找不到资源编号 " + std::to_string(id) + "（未注册？）");
        return nullptr;
    }
    SDL_IOStream* stream = SDL_IOFromFile(path.c_str(), "rb");
    if (stream == nullptr) {
        LogError("打不开资源 " + std::to_string(id) + "：" + path + "：" + SDL_GetError());
    }
    return stream;
}
