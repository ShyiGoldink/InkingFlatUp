#pragma once

#include <input/KeyboardInput.h>
#include <input/MouseInput.h>
#include <widget/InkingWidget.h>
#include <event/InkingEvent.h>
#include <InkingConfig.h>

#include <functional>
#include <string>
#include <vector>

//前向声明
class InkingScene;

class InkingWindow : public InkingWidget {
public:
    static InkingWindow& Instance() noexcept {
        static InkingWindow* inst = new InkingWindow();
        return *inst;
    }
    InkingWindow(const InkingWindow&) = delete;
    InkingWindow& operator=(const InkingWindow&) = delete;

    //窗口数据与设置
    //窗口实际像素宽度
    int GetWindowWidth() const noexcept;
    //窗口实际像素高度
    int GetWindowHeight() const noexcept;
    //设置窗口实际像素宽度
    bool SetWindowWidth(int width);
    //设置窗口实际像素高度
    bool SetWindowHeight(int height);
    //获取当前正在渲染的场景
    InkingScene* GetCurrentScene() const;
    //运行期设置窗口是否无边框
    bool SetBorderless(bool borderless);
    //现在是否无边框
    bool IsBorderless() const noexcept;
    //运行期设置窗口是否永远置顶
    bool SetAlwaysOnTop(bool alwaysOnTop);
    //现在窗口是否置顶，返回申请值，不保证系统已实施
    bool IsAlwaysOnTop() const noexcept;
    //窗口左上角的屏幕坐标X，用于无边框下的自绘标题栏的观测
    int GetWindowX() const noexcept;
    //窗口左上角的屏幕坐标Y，用于无边框下的自绘标题栏的观测
    int GetWindowY() const noexcept;
    //把窗口按照像素移动
    void MoveWindowBy(int dx, int dy);
    //窗口最小化入口
    void MinimizeWindow();
    //设置全屏
    bool SetFullscreen(bool fullscreen);
    //是否全屏
    bool IsFullscreen() const noexcept;
    //快捷切换，将屏幕状态切换到全屏/非全屏
    void ToggleFullscreen();
    //设置窗口圆角
    bool SetRoundedCorners(bool rounded);
    //是否请求窗口的圆角
    bool IsRoundedCornersRequested() const noexcept;

    //窗口启用与渲染
    //以WindowConfig为基础，加载窗口设置
    void Init();
    //基于场景名渲染场景，同一时间只能渲染一个场景
    int Show(const std::string& sceneName = "");
    //窗口是否建立
    bool HasWindow() const noexcept;

    //窗口关闭
    //请求关闭主循环，等价于关闭程序
    void RequestClose();
    //请求关闭主循环，并指定进程的退出码
    void RequestClose(int exitCode);
    //返回如此本次退出的退出码
    int GetExitCode() const noexcept;
    //是否有人请求过关窗，自检用
    bool IsCloseRequested() const noexcept;
    //设置确认回调
    void SetExitConfirmHandler(std::function<bool()>);

    //窗口缩放
    //最小缩放
    static constexpr float kMinZoom = 0.25f;
    //最大缩放的上限
    static constexpr float kMaxZoom = 4.0f;
    //缩放档位表，基于当前机器显示器可用尺寸，选择候选值中可以在窗口下的档位
    std::vector<float> GetZoomLadder() const;
    //设置一个缩放档位，会吸附到最近档位
    bool SetZoom(float zoom);
    //按档位前进/后退
    bool ZoomBy(int steps);
    //当前缩放，1.0时等于设计大小
    float GetZoom() const noexcept;

    //窗口颜色
    //设置窗口底层颜色，默认底层颜色由Init通过InkingConfig获取并设置
    void SetBackgroundColor(std::uint32_t argb) noexcept;
    //获取窗口底层颜色
    std::uint32_t GetBackgroundColor() const noexcept;
    //设置背景板颜色，默认背景板颜色由Init通过InkingConfig获取
    void SetBackdrop(std::uint32_t argb, const char* token = nullptr) noexcept;
    //背景板颜色
    std::uint32_t GetBackdropColor() const noexcept;

    //测试与自检
    //打开场景，但不进入渲染阶段
    bool Open(const std::string& sceneName = "");
    //只跑一帧就返回
    bool PumpOnce();
    //跑传入的帧数
    int RunFrames(int frameCount);
    //设置虚假的渲染帧的长度来测试和抓帧
    void SetFixedDelta(float seconds);
    //当前虚假的渲染帧长度
    float GetFixedDelta() const noexcept;
    //在n渲染帧结束后，加一个任务
    void RunAfterFrames(int frames, std::function<void()> task);
    //离屏渲染一张图
    static bool RenderToPicture(const std::string& path, int width, int height,const std::string& sceneName = "");
    //把下一帧存成图片
    bool RequestCapture(const std::string& path);
    //立即把当前渲染目标存成图片，返回是否真的写成功
    bool Capture(const std::string& path);
    //有没有排着队的截图请求
    bool HasPendingCapture() const noexcept;

    //光标
    //返回光标切换的次数
    std::uint64_t GetCursorUpdateCount() const noexcept;

    //事件
    //全屏状态改变事件
    InkingEvent<bool> fullscreenChanged;

private:
    InkingWindow();

    //显式释放 SDL 窗口/渲染器/纹理/光标，复位帧状态
    void Close();
    //帧内驱动全局快捷键并消费命中按键
    void DispatchShortcuts(InkingKeyboardInput& keyboard);
    //跑一帧，顺序与主循环一致
    bool stepFrame();

    //缩放
    //把缩放落到窗口上
    void applyZoom(float zoom);
    //当前看起来是几倍，有窗口就按真实逻辑尺寸反推，没有就用记录值。
    float effectiveZoom() const noexcept;
    //窗口所在显示器能装下的最大缩放
    float maxUsableZoom() const noexcept;

    //窗口数据
    //窗口设计宽度
    int _windowWidth  = InkingConfig::GetDesignWidth();
    //窗口设计高度
    int _windowHeight = InkingConfig::GetDesignHeight();
    //无边框开关
    bool _borderless = false;
    //置顶开关
    bool _alwaysOnTop = false;
    //返回标志是否进入窗口，建窗后从SDL_GetWindowFlags读回的答案
    bool _transparentApplied = false;
    //窗口左上角的屏幕坐标X
    int _windowX = 0;
    //窗口左上角的屏幕坐标Y
    int _windowY = 0;
    //窗口清屏色
    std::uint32_t _backgroundColor = InkingConfig::Color(ColorKey::Background);
    //窗口背景板颜色
    std::uint32_t _backdropColor = 0u;
    //窗口圆角请求值，默认不开圆角
    bool _roundedCorners = false;
    //是否全屏
    bool _fullscreen = false;
    //缩放档位
    float _zoom = 1.0f;

    //测试
    //传入的虚假渲染帧帧长
    float _fixedDelta = 0.0f;

    //窗口关闭
    //退出确认
    std::function<bool()> _exitConfirm{};
    //关窗请求
    bool _closeRequested = false;
    //正常退出码
    int _exitCode = 0;

    //输入
    //鼠标输入
    InkingMouseInput _mouseInput;
    //键盘输入
    InkingKeyboardInput _keyboardInput;
};
