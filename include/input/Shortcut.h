#pragma once

/*
快捷键结构体
*/

#include <string_view>
#include <cstdint>
#include <string>


//前向声明
struct InkingKeyEvent;

//快捷键结构体，一个由修饰键位掩码和主键组合的快捷键
class InkingShortcut {
public:
    // 修饰键位，名字对齐 SDL 的 KMOD，但这里只是普通常量，不依赖SDL头
    static constexpr std::uint8_t kShift = 1u;
    static constexpr std::uint8_t kCtrl  = 2u;
    static constexpr std::uint8_t kAlt   = 4u;
    static constexpr std::uint8_t kSuper = 8u;

    //SDL_Keycode 的数值，0 表示没绑定
    std::int32_t key = 0;
    //修饰键位掩码
    std::uint8_t modifiers = 0;
    //长按是否重复触发
    bool allowRepeat = false;

    InkingShortcut() = default;
    InkingShortcut(std::int32_t keyCode, std::uint8_t modifierMask,
             bool repeats = false) noexcept
        : key(keyCode), modifiers(modifierMask), allowRepeat(repeats) {}

    //空快捷键
    bool Empty() const noexcept { return key == 0; }
    //严格判断本次按键是不是本快捷键
    bool Matches(const InkingKeyEvent& event) const noexcept;
    //解析多修饰键的写法
    static InkingShortcut Parse(std::string_view text, bool* ok = nullptr);
    //将快捷键写为人类可读内容
    std::string ToString() const;

    bool operator==(const InkingShortcut& other) const noexcept {
        return key == other.key && modifiers == other.modifiers
            && allowRepeat == other.allowRepeat;
    }
    bool operator!=(const InkingShortcut& other) const noexcept {
        return !(*this == other);
    }
};

