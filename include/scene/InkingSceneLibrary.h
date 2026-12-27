#pragma once

#include <cstddef>
#include <memory>
#include <string>
#include <vector>

//前向声明
struct SDL_Renderer;

class InkingScene;

//登记与查找场景、调度预加载、并负责对显式接管的场景销毁。
class InkingSceneLibrary {
public:
    //注册的结果
    enum class RegisterResult {
        Ok,         //注册成功
        NameTaken,  //同名场景已在库中
        Invalid,    //名字为空或指针为空
    };

    //登记一个场景。不接受同名场景。返回注册结果
    static RegisterResult RegisterScene(const std::string& sceneName,InkingScene* scene);
    //注销一个场景，前提是sceneName为传入参数scene的真名
    static void UnregisterScene(const std::string& sceneName, InkingScene* scene);
    //按名字找场景；没注册过返回 nullptr
    static InkingScene* FindScene(const std::string& sceneName);
    //从Library中找到并关掉一个不活跃，不在预加载的场景的渲染。
    static bool CloseScene(const std::string& sceneName);

    //预加载
    //一次真异步的预加载，场景的预加载请求受理之后才会返回true
    static bool PreloadScene(const std::string& sceneName);
    //主循环帧首调一次，调用预加载场景需要在主线程继续的内容
    static void DrainPreloadCompletions();

    //所有权与销毁
    //将场景的所有权交给库，便于场景管理器直接销毁
    static bool AdoptScene(std::unique_ptr<InkingScene> scene);
    //销毁一个由Library接管的存在的非活跃场景，实质是交给待销毁队列
    static bool DestroyScene(const std::string& sceneName);
    //帧末执行待销毁队列
    static std::size_t CommitPendingDestructions();

    //场景活跃
    //把某个场景设为当前活跃（正在渲染）的那个
    static void SetActiveScene(InkingScene* scene);
    //返回当前活跃（正在渲染）的场景
    static InkingScene* GetActiveScene();
    //渲染当前活跃的场景，窗口层每帧调用
    static bool RenderScene(SDL_Renderer* renderer);

    //场景查询
    //取当前登记过的所有场景名，主要用于自检与枚举
    static std::vector<std::string> GetAllSceneNames();
    //返回当前库里有多少个场景
    static std::size_t SceneCount();
    //返回某个名字是否已经被占用
    static bool IsNameTaken(const std::string& sceneName);
private:
    InkingSceneLibrary() = delete;
    ~InkingSceneLibrary() = delete;
};

