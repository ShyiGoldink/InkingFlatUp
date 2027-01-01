#pragma once

//资源管理器：资源登记与按 id 取用，进程内单例

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>

//前向声明，避免公共头把 SDL3 拖进来
struct SDL_IOStream;

//一条资源来源记录
struct InkingAssetEntry {
    //资源编号（0 保留为无效）
    std::uint32_t assetId = 0;
    //资源名称（文件名，可含相对子目录），与资源根拼合成绝对路径
    std::string name;
    //资源备注
    std::string remarks;
};

class InkingAssetManager {
public:
    //懒加载单例
    static InkingAssetManager& Instance() noexcept {
        static InkingAssetManager* inst = new InkingAssetManager();
        return *inst;
    }
    InkingAssetManager(const InkingAssetManager&) = delete;
    InkingAssetManager& operator=(const InkingAssetManager&) = delete;
    InkingAssetManager(InkingAssetManager&&) = delete;
    InkingAssetManager& operator=(InkingAssetManager&&) = delete;

    //注册一个资源，请勿同一编号重新注册，会导致资源覆盖
    void RegisterAsset(InkingAssetEntry entry);
    //唯一加载入口，基于 id 取流；失败返回 nullptr，成功时调用方负责 SDL_CloseIO
    SDL_IOStream* OpenAsset(std::uint32_t id);
    //诊断/工具用：id 对应的绝对路径；未注册返回空串
    std::string ResolveAssetPath(std::uint32_t id) const;
private:
    InkingAssetManager();
    ~InkingAssetManager();

    //基于 Id 获取资源绝对路径
    std::string GetResourceById(std::uint32_t id) const;
    //初始化：把 InkingConfig 的相对资源根解析成本机绝对路径，同时注册资源
    void init();
    //初始化注册所有资源（实现在 Golden 生成的 InkingAssetLibrary.cpp 里）
    void RegisterAllAssets();
    //注册我的资源（实现位于MyAssetLivrary.cpp）
    void RegisterMyAssets();

    //资源储存
    std::unordered_map<std::uint32_t, InkingAssetEntry> _assets;
    //资源根绝对路径（不带结尾分隔符）
    std::string _rootPath;
    //保护 _assets 与 _rootPath（资源可能从异步任务线程加载）
    mutable std::mutex _mutex;
};
