#pragma once

// 三态外观能力接口：普通、悬停、按下三态及显示值推进

#include <dataStruct/InkingTransform.h>

#include <cstdint>

// 三态的顺序即优先级：按下 > 悬停 > 普通
enum class InkingThreeState : std::uint8_t {
    Normal = 0,  // 普通
    Hover,       // 悬停
    Pressed,     // 按下
};

class InkingThreeStateAble {
public:
    virtual ~InkingThreeStateAble() = default;

    // 设置指针是否悬停，返回状态是否改变
    virtual bool SetHovered(bool hovered) noexcept = 0;
    // 设置指针是否按下，返回状态是否改变
    virtual bool SetPressed(bool pressed) noexcept = 0;
    // 当前目标状态
    virtual InkingThreeState GetState() const noexcept = 0;
    // 当前实际显示颜色，过渡进行中返回插值结果
    virtual std::uint32_t GetDisplayColor() const noexcept = 0;
    // 当前实际显示的变换，过渡进行中返回插值结果
    virtual const InkingTransformSpec& GetDisplayTransform() const noexcept = 0;
    // 当前实际显示的尺寸，x=宽、y=高，设计坐标；过渡进行中返回插值结果，不启用每态尺寸时返回组件自身宽高
    virtual InkingVec2 GetDisplaySize() const noexcept = 0;
    // 每渲染帧推进一次过渡，返回显示值是否改变
    virtual bool Advance(float deltaSeconds) noexcept = 0;
};
