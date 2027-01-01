#pragma once

/*
 * 布局数据层（纯数据，不依赖 InkingWidget）：
 * 排列模式（横向/纵向/网格）+ Layout 内部填充模式（严格/自动）+
 * 被排列者选项（自动占满空隙/不改变大小）+ 配置与求解输入输出。
 *
 * 约定（2026-12-31 与作者逐条定稿）：
 * - 横向数量/纵向数量是复用参数，各排列模式各取所需，用不到的不关心；
 * - 单位全部是设计坐标，Layout 只写回位置（改锚点）与尺寸（Resize），
 *   绝不修改 offsetX / offsetY（微调位移留给用户）。
 */

#include <cstdint>

// 排列模式：横向排列、纵向排列、网格排列。
enum class InkingLayoutMode : std::uint8_t {
    Horizontal = 0,  // 横向排列（只看横向数量）
    Vertical,        // 纵向排列（只看纵向数量）
    Grid,            // 网格排列（看横向/纵向数量，不看内部填充模式）
};

// Layout 自身的内部填充模式：严格 = 不允许换行换列；自动 = 允许换行/换列。
enum class InkingLayoutFillMode : std::uint8_t {
    Strict = 0,
    Auto,
};

// 被排列者的选项：Unchanged = 不改变大小；Auto = 放大缩小尽可能占满空隙。
enum class InkingLayoutItemMode : std::uint8_t {
    Unchanged = 0,  // 默认保守值：布局不改它的自然尺寸
    Auto,           // 富余放大、不足缩小（下限 2px），Grid 中撑满格子
};

// 尺寸下限：自动尺寸最小为 2px 设计大小，不足 2px 夹到 2px 并允许超出容器。
struct InkingLayoutLimit {
    static constexpr int minSize = 2;
};

// 拥有者级布局配置（对应初始化参数里的后 6 项；第 1 项“持有者”由构造绑定）。
struct InkingLayoutSpec {
    int horizontalCount = 0;  // 横向数量：H 自动换行时每排个数（0=按宽塞）；Grid 可见窗口列数 C（0=按宽推算）
    int verticalCount = 0;    // 纵向数量：V 自动换列时每列个数（0=按高塞）；Grid 可见窗口行数 R（0=按高推算）
    InkingLayoutMode mode = InkingLayoutMode::Horizontal;
    InkingLayoutFillMode fillMode = InkingLayoutFillMode::Strict;
    float horizontalGap = 0.0f;  // 横向空隙：永远管 X 方向（左右）间距
    float verticalGap = 0.0f;    // 纵向空隙：永远管 Y 方向（上下）间距
};

// 求解器输入的一个孩子（自然尺寸在接线层做了“防上次写回污染”处理，非当前屏幕宽）。
struct InkingLayoutItemInput {
    float naturalWidth = 0.0f;   // 自然设计宽
    float naturalHeight = 0.0f;  // 自然设计高
    InkingLayoutItemMode itemMode = InkingLayoutItemMode::Unchanged;
};

// 求解器输出的矩形：相对父组件左上角（不含用户 offset），尺寸与位置已取整为设计整数。
struct InkingLayoutItemOutput {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};
