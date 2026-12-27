#pragma once

/*
请勿在本头文件中引入任何标准库，目的是为了减少此头文件的大小
颜色值用内建 unsigned int（本框架目标平台为 32 位 unsigned，即 AARRGGBB）
下标用内建 unsigned int（enum class 显式转）
颜色表用定长 C 数组，不再需要 std::array / std::size_t
*/

//Tag的类型,只允许向后增加，或者改动增加的内容，不允许修改原生内容
enum class Tag : unsigned int {
    Window = 0,
    Scene,
    Component,
    Field,
    Void
};

static_assert(sizeof(unsigned int) >= 4,"InkingConfig 需要至少 32 位的 unsigned int 承载 AARRGGBB");

// 颜色的具体配置 | 只允许在 Background 和 Count 之间追加/删除
// 生成器（Golden）按同一顺序向每个主题的 colors 写入值
enum class ColorKey : unsigned int {
    Background = 0,     // #FCFAF8 主背景 / 弹层底
    SurfaceWhite,       // #FFFFFF 输入区 / 文本编辑区
    SurfaceLow,         // #F3F1EF 低层表面 / 按钮常态
    SurfaceHigh,        // #F8F6F4 高层表面 / 按钮悬停
    SurfaceLowest,      // #EBE9E6 凹陷面 / 禁用按钮底
    Border,             // #D1CDC8 分隔线 / 常规边框
    Accent,             // #9380C2 强调紫 / 按钮按下底
    AccentHover,        // #A28FD0 强调悬停 / 悬停边框
    TextPrimary,        // #1C1C1C 正文
    TextSecondary,      // #585858 次要说明
    TextDisabled,       // #888888 禁用 / 占位 / 只读
    TextOnAccent,       // #FFFFFF 压在强调色上的文字
    Count,              // 哨兵
};

// 可选主题 | 生成器按同一顺序向 InkingConfig::_kThemes 写入
enum class ThemeKey : unsigned int {
    ModernBrightPurple = 0,   // 默认主题
    Count,                    // 哨兵
};

struct InkingTheme {
    ThemeKey name;
    unsigned int colors[static_cast<unsigned int>(ColorKey::Count)];
};

// 配置 = 编译期常量表 + 一个运行期“当前主题下标”。
// 没有运行期初始化拷贝：_currentTheme 只是 0 的常量初始化，切换只改下标；
// 用户手改或 Golden 整段覆盖时，只替换 class InkingConfig 内部的“配置值区”。
class InkingConfig {
public:
    // 读取当前主题的某项颜色 | 运行期可用，切主题后自动跟着变
    static unsigned int Color(ColorKey key) noexcept {
        return _kThemes[_currentTheme].colors[static_cast<unsigned int>(key)];
    }
    static const InkingTheme& CurrentTheme() noexcept {
        return _kThemes[_currentTheme];
    }
    static ThemeKey CurrentThemeKey() noexcept {
        return _kThemes[_currentTheme].name;
    }
    // 运行期切换主题；非法 key 不动原主题并返回 false
    static bool SwitchTheme(ThemeKey key) noexcept {
        const unsigned int index = static_cast<unsigned int>(key);
        if (index >= static_cast<unsigned int>(ThemeKey::Count)) {
            return false;
        }
        _currentTheme = index;
        return true;
    }
    static constexpr bool Borderless() noexcept { return _borderless; }
    static constexpr bool Transparent() noexcept { return _transparent; }
    static constexpr bool RoundedCorners() noexcept { return _roundedCorners; }
    // 当前主题的主背景（窗口最底层颜色）
    static unsigned int Background() noexcept { return Color(ColorKey::Background); }
    static constexpr unsigned int Backdrop() noexcept { return _backdrop; }
    static constexpr bool IsFullScreen() noexcept { return _isFullScreen; }
    static constexpr int GetDesignWidth()noexcept{ return _designWidth;}
    static constexpr int GetDesignHeight() noexcept{return _designHeight;}

private:
    static constexpr InkingTheme _kThemes[] = {
        {
            ThemeKey::ModernBrightPurple,
            {
                0xFFFCFAF8u,  // Background    主背景 / 弹层底
                0xFFFFFFFFu,  // SurfaceWhite  输入区 / 文本编辑区
                0xFFF3F1EFu,  // SurfaceLow    低层表面 / 按钮常态
                0xFFF8F6F4u,  // SurfaceHigh   高层表面 / 按钮悬停
                0xFFEBE9E6u,  // SurfaceLowest 凹陷面 / 禁用按钮底
                0xFFD1CDC8u,  // Border        分隔线 / 常规边框
                0xFF9380C2u,  // Accent        强调紫 / 按钮按下底
                0xFFA28FD0u,  // AccentHover   强调悬停 / 悬停边框
                0xFF1C1C1Cu,  // TextPrimary   正文
                0xFF585858u,  // TextSecondary 次要说明
                0xFF888888u,  // TextDisabled  禁用 / 占位 / 只读
                0xFFFFFFFFu,  // TextOnAccent  压在强调色上的文字
            },
        },
    };
    static_assert(sizeof(_kThemes) / sizeof(_kThemes[0]) ==
                      static_cast<unsigned int>(ThemeKey::Count),
                  "_kThemes 项数与 ThemeKey 不一致");

    //当前主题下标（常量初始化为 0 = ModernBrightPurple；唯一切换入口是 SwitchTheme）
    inline static unsigned int _currentTheme = 0;

    //窗口是否有边框
    static constexpr bool _borderless = false;
    //窗口是否透明（没有最底层颜色）
    static constexpr bool _transparent = false;
    //窗口是否要有圆角
    static constexpr bool _roundedCorners = false;
    //letterbox 的留白颜色（纯黑不透明）
    static constexpr unsigned int _backdrop = 0xFF000000u;
    //是否启动即全屏
    static constexpr bool _isFullScreen = false;
    //设计宽度
    static constexpr int _designWidth = 1080;
    //设计高度
    static constexpr int _designHeight = 720;
};
