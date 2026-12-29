#include <scene/InkingSceneLibrary.h>

#include <unordered_map>
#include <utility>
#include <cstdio>
#include <memory>
#include <vector>

#include <scene/InkingScene.h>

namespace {

constexpr const char* kLogModule = "InkingSceneLibrary";

using SceneMap = std::unordered_map<std::string, InkingScene*>;

// 用函数内静态量，避免登记表与静态构造的场景之间出现静态初始化/析构顺序问题。
SceneMap& scenes() {
    static SceneMap instance;
    return instance;
}

InkingScene*& activeScene() {
    static InkingScene* scene = nullptr;
    return scene;
}

std::vector<std::unique_ptr<InkingScene>>& ownedScenes() {
    static std::vector<std::unique_ptr<InkingScene>> instance;
    return instance;
}

std::vector<std::unique_ptr<InkingScene>>& pendingDestroy() {
    static std::vector<std::unique_ptr<InkingScene>> instance;
    return instance;
}

void Warn(const std::string& message) {
    std::fprintf(stderr, "[%s] %s\n", kLogModule, message.c_str());
}

}  // namespace

InkingSceneLibrary::RegisterResult InkingSceneLibrary::RegisterScene(
    const std::string& sceneName, InkingScene* scene) {
    if (scene == nullptr || sceneName.empty()) {
        return RegisterResult::Invalid;
    }

    SceneMap& table = scenes();
    if (table.find(sceneName) != table.end()) {
        return RegisterResult::NameTaken;
    }

    table.emplace(sceneName, scene);
    return RegisterResult::Ok;
}

void InkingSceneLibrary::UnregisterScene(const std::string& sceneName,
                                         InkingScene* scene) {
    if (scene == nullptr) {
        return;
    }

    SceneMap& table = scenes();
    const auto it = table.find(sceneName);
    if (it == table.end() || it->second != scene) {
        return;
    }

    table.erase(it);
    if (activeScene() == scene) {
        activeScene() = nullptr;
    }
}

InkingScene* InkingSceneLibrary::FindScene(const std::string& sceneName) {
    const SceneMap& table = scenes();
    const auto it = table.find(sceneName);
    return it != table.end() ? it->second : nullptr;
}

bool InkingSceneLibrary::CloseScene(const std::string& sceneName) {
    InkingScene* scene = FindScene(sceneName);
    if (scene == nullptr) {
        return false;
    }

    if (scene == activeScene()
        || scene->GetPreloadState() == InkingScene::PreloadState::Queued
        || scene->HasUndeliveredPreloadFinish()) {
        Warn("refusing to close scene " + sceneName
             + " (active, preloading, or preload result undelivered)");
        return false;
    }

    scene->MarkClosed();
    UnregisterScene(sceneName, scene);
    return true;
}

bool InkingSceneLibrary::PreloadScene(const std::string& sceneName) {
    InkingScene* scene = FindScene(sceneName);
    if (scene == nullptr) {
        return false;
    }
    return scene->RequestPreload();
}

void InkingSceneLibrary::DrainPreloadCompletions() {
    while (true) {
        InkingScene* scene = nullptr;
        for (const auto& pair : scenes()) {
            if (pair.second != nullptr
                && pair.second->HasUndeliveredPreloadFinish()) {
                scene = pair.second;
                break;
            }
        }
        if (scene == nullptr) {
            return;
        }
        scene->ConsumePreloadFinish();
    }
}

bool InkingSceneLibrary::AdoptScene(std::unique_ptr<InkingScene> scene) {
    if (scene == nullptr) {
        return false;
    }

    for (const auto& item : ownedScenes()) {
        if (item.get() == scene.get()) {
            return false;
        }
    }

    ownedScenes().push_back(std::move(scene));
    return true;
}

bool InkingSceneLibrary::DestroyScene(const std::string& sceneName) {
    InkingScene* scene = FindScene(sceneName);
    if (scene == nullptr) {
        return false;
    }

    if (scene == activeScene()
        || scene->GetPreloadState() == InkingScene::PreloadState::Queued
        || scene->HasUndeliveredPreloadFinish()) {
        Warn("refusing to destroy scene " + sceneName
             + " (active, preloading, or preload result undelivered)");
        return false;
    }

    std::vector<std::unique_ptr<InkingScene>>& owned = ownedScenes();
    for (auto it = owned.begin(); it != owned.end(); ++it) {
        if (it->get() != scene) {
            continue;
        }

        std::unique_ptr<InkingScene> holder = std::move(*it);
        owned.erase(it);

        scene->MarkClosed();
        UnregisterScene(sceneName, scene);
        pendingDestroy().push_back(std::move(holder));
        return true;
    }

    return false;
}

std::size_t InkingSceneLibrary::CommitPendingDestructions() {
    std::vector<std::unique_ptr<InkingScene>>& pending = pendingDestroy();
    const std::size_t count = pending.size();
    pending.clear();
    return count;
}

void InkingSceneLibrary::SetActiveScene(InkingScene* scene) {
    InkingScene*& current = activeScene();
    if (current == scene) {
        return;
    }

    if (current != nullptr) {
        current->SetActiveFromLibrary(false);
    }

    current = scene;

    if (current != nullptr) {
        current->SetActiveFromLibrary(true);
    }
}

InkingScene* InkingSceneLibrary::GetActiveScene() {
    return activeScene();
}

bool InkingSceneLibrary::RenderScene(SDL_Renderer* renderer) {
    InkingScene* scene = activeScene();
    if (scene == nullptr || renderer == nullptr) {
        return false;
    }

    // 回补点(Todo12): 搬入 InkingText 后此处先调 BeginTextFrame(renderer)
    scene->Render(renderer);
    return true;
}

std::vector<std::string> InkingSceneLibrary::GetAllSceneNames() {
    std::vector<std::string> names;
    names.reserve(scenes().size());
    for (const auto& pair : scenes()) {
        names.push_back(pair.first);
    }
    return names;
}

std::size_t InkingSceneLibrary::SceneCount() {
    return scenes().size();
}

bool InkingSceneLibrary::IsNameTaken(const std::string& sceneName) {
    return scenes().find(sceneName) != scenes().end();
}
