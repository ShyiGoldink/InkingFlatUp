#pragma once

//资源管理器：资源登记与按 id 取用，进程内单例

#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

//前向声明，避免公共头把 SDL3 拖进来
struct SDL_IOStream;

//默认字体霞鹜文楷 Lite 的资源编号，与 Golden 锁定编号 DEFAULT_FONT_ASSET_ID 对齐，
//对应 Font/LXGWWenKaiLite-Regular.ttf
inline constexpr std::uint32_t kInkingDefaultFontAssetId = 2;

//一条资源来源记录
struct InkingAssetEntry {
    //资源编号（0 保留为无效）
    std::uint32_t assetId = 0;
    //资源名称（文件名，可含相对子目录），与资源根拼合成绝对路径；图集子图时仅作唯一逻辑名
    std::string name;
    //资源备注
    std::string remarks;
    //atlasAssetId == 0 表示独立文件资源（图集页本身也是这种，name 是真实文件路径）
    //atlasAssetId != 0 表示图集子图（atlasAssetId 指向图集页资源，name 仅作唯一逻辑名）
    //atlasX/Y/W/H 是子图在图集页里的像素矩形
    std::uint32_t atlasAssetId = 0;
    int atlasX = 0;
    int atlasY = 0;
    int atlasW = 0;
    int atlasH = 0;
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

    //注册一个资源；同一 assetId 只允许一次，编号已存在时拒绝覆盖（保留先注册项）并打 WARN
    void RegisterAsset(InkingAssetEntry entry);
    //加锁把条目拷贝到 out，未找到返回 false；不向外暴露锁外指针
    bool GetAssetEntry(std::uint32_t id, InkingAssetEntry& out) const;
    //按 id 读取独立文件来源资源的字节数组并自动关闭内部流
    //id 为 0、未注册、子图条目或读取失败返回空 vector；若以后做资产解密在此统一处理
    std::vector<std::uint8_t> ReadAssetData(std::uint32_t id);
    //诊断/工具用：id 对应的绝对路径；未注册返回空串
    std::string ResolveAssetPath(std::uint32_t id) const;
private:
    InkingAssetManager();
    ~InkingAssetManager();

    //仅类内部读取来源文件流；外部业务通过公开接口拿字节或走图片接口
    SDL_IOStream* OpenAsset(std::uint32_t id);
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
