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
    std::lock_guard<std::mutex> guard(_mutex);
    auto [it, inserted] = _assets.insert_or_assign(entry.assetId, std::move(entry));
    if (!inserted) {
        LogWarn("资源编号重复，后注册的覆盖先注册的：" + std::to_string(it->first));
    }
}

std::string InkingAssetManager::GetResourceById(std::uint32_t id) const {
    std::lock_guard<std::mutex> guard(_mutex);
    const auto it = _assets.find(id);
    if (it == _assets.end() || it->second.name.empty()) {
        return {};
    }
    return JoinPath(_rootPath, NormalizeSeparators(it->second.name));
}

std::string InkingAssetManager::ResolveAssetPath(std::uint32_t id) const {
    return GetResourceById(id);
}

SDL_IOStream* InkingAssetManager::OpenAsset(std::uint32_t id) {
    const std::string path = GetResourceById(id);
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
