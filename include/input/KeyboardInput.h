#pragma once

/*
键盘输入
状态可以轮询、事件可以订阅
状态（InkingKeyboardState）：适合"按住方向键就移动""现在在不在打字"这类每帧问一次的问题。
事件（InkingKeyInputEvent）：适合"按下 Enter 就提交"这类一次性反应。
只累积SDL的事件,具体怎么做由场景管理
*/

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

//前向声明
union SDL_Event;

/*
 一次按键（按下 / 抬起）。
 key的值就是 SDL 的 SDL_Keycode；使用std::int32_t来避免 SDL 拖进公开头。
 组件要写可读的键名就#include <SDL3/SDL_keycode.h>用SDLK_*常量去比
 scancode是物理键位,与键盘布局无关.
*/
struct InkingKeyEvent {
    std::int32_t key = 0;       //SDL_Keycode
    std::int32_t scancode = 0;  //物理键位
    bool repeat = false;        //长按重复
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool super = false;
};

//本帧累积的一个事件。三种：按下、抬起、文本。
struct InkingKeyInputEvent {
    enum class Kind { Down, Up, Text };
    Kind kind = Kind::Down;
    InkingKeyEvent key{};//Kind::Down / Kind::Up 时有效
    std::string text;//Kind::Text 时有效
};

//键盘的跨帧状态.打字的状态变化会作为事件推给焦点组件,非输入法正在组合的语义
class InkingKeyboardState {
public:
    //按键key是否被按下了
    bool IsKeyDown(std::int32_t key) const noexcept;
    //坐标按键scancode是否被按下
    bool IsScancodeDown(std::int32_t scancode) const noexcept;
    //Shift是否被按下
    bool IsShiftDown() const noexcept { return _shift; }
    //Ctrl是否被按下了
    bool IsCtrlDown() const noexcept { return _ctrl; }
    //Alt是否被按下
    bool IsAltDown() const noexcept { return _alt; }
    //Win/super是否被按下
    bool IsSuperDown() const noexcept { return _super; }
    //现在是否有任何键被按着
    bool IsTyping() const noexcept { return !_down.empty(); }
    //现在按着几个键（自检与诊断用）
    std::size_t DownCount() const noexcept { return _down.size(); }

    //InkingKeyboardInput使用
    //按下
    void Press(std::int32_t key, std::int32_t scancode) noexcept;
    //松手
    void Release(std::int32_t key) noexcept;
    //修饰键（shitf，ctrl，alt，win/super）
    void SetModifiers(bool shift, bool ctrl, bool alt, bool super) noexcept;
    //清掉所有的按着的状态和修饰键，用于失去窗口焦点时调用
    void ClearHeldKeys() noexcept {
        _down.clear();
        _shift = false;
        _ctrl = false;
        _alt = false;
        _super = false;
    }

private:
    struct DownKey {
        std::int32_t key = 0;
        std::int32_t scancode = 0;
    };
    //线性储存按下的键
    std::vector<DownKey> _down;

    bool _shift = false;
    bool _ctrl = false;
    bool _alt = false;
    bool _super = false;
};

//键盘输入的数据类，储存数据，管理状态
class InkingKeyboardInput {
public:
    //由 SDL 事件循环直接驱动进行数据管理
    void UpdateFromSDL(const SDL_Event& event);
    //帧末清理，只清除本帧事件，不清理下一帧按下的键
    void ResetFrameFlags() noexcept;

    //窗口层“SDL_EVENT_WINDOW_FOCUS_LOST”失去焦点时清除按着的状态
    void ClearHeldKeys() noexcept { _state.ClearHeldKeys(); }
    //获取键盘状态
    const InkingKeyboardState& GetState() const noexcept { return _state; }
    //本帧累积的事件
    const std::vector<InkingKeyInputEvent>& GetFrameEvents() const noexcept {
        return _events;
    }
    //删掉本帧的第index条事件
    bool ConsumeFrameEvent(std::size_t index) noexcept;

private:
    //键盘状态
    InkingKeyboardState _state{};
    //键盘输入事件
    std::vector<InkingKeyInputEvent> _events{};
};

