#pragma once

//前向声明
union SDL_Event;

#include <cstdint>

#include <input/PointerButton.h>

/*
InkingMouseInput 负责维护鼠标状态；
它不直接负责 hit test，也不负责渲染更新。
命中检测和事件投递应由 Scene / InputRouter 在下一帧做
*/

//鼠标坐标
struct InkingMousePosition {
    int x = 0;
    int y = 0;
};

//鼠标在设计维度下的坐标
struct InkingMousePoint {
    float x = 0.0f;
    float y = 0.0f;
};

//鼠标状态
struct InkingMouseState {
    //窗口像素，SDL 事件给的原样
    InkingMousePosition position{};
    //设计坐标，由窗口层换算后写入，每帧一次
    InkingMousePoint design{};
    //左键状态
    bool leftButtonDown = false;
    //右键状态
    bool rightButtonDown = false;
    //中键状态
    bool middleButtonDown = false;
    //鼠标是否移动
    bool moved = false;

    //这次按下属于鼠标还是触摸
    InkingPointerSource source = InkingPointerSource::Mouse;
    //本帧累积的滚轮向上增量
    float wheelX = 0.0f;
    //本帧累积的滚轮向下增量
    float wheelY = 0.0f;
};

class InkingMouseInput {
public:
    InkingMouseInput() = default;

    //由 SDL3 事件循环直接驱动。移动、按下、抬起都在这里更新状态
    void UpdateFromSDL(const SDL_Event& event);
    //写入窗口坐标到设计坐标的换算结果
    void SetDesignPosition(float x, float y) noexcept;
    //换算窗口的像素尺寸
    void SetWindowSize(float width, float height) noexcept;
    
    //当前有按着，基于触摸合成的指针
    bool IsTouchActive() const noexcept;
    //现在认的是哪根手指，0为没有，自检用
    std::int64_t GetTouchFinger() const noexcept;
    // 每一帧结束时清理瞬时状态，避免 moved 持续影响后续逻辑。
    void ResetFrameFlags() noexcept;

    const InkingMouseState& GetState() const noexcept;

    //按键状态
    //左键是否被按着
    bool IsLeftDown() const noexcept;
    //右键是否被按着
    bool IsRightDown() const noexcept;
    //中键是否被按着
    bool IsMiddleDown() const noexcept;
    //鼠标是否移动
    bool IsMoved() const noexcept;

    //滚轮状态
    //本帧累积的滚轮向上增量
    float GetWheelX() const noexcept;
    //本帧累积的滚轮向下增量
    float GetWheelY() const noexcept;
    //本帧是否滚过轮子
    bool IsWheelScrolled() const noexcept;
private:
    //鼠标状态
    InkingMouseState state_{};
    
    //基于触摸合成的指针数量
    std::int64_t touchFinger_ = 0;
    //是否有触摸
    bool touchActive_ = false;

    //窗口像素宽度
    float windowWidth_ = 0.0f;
    //窗口像素高度
    float windowHeight_ = 0.0f;
};

