#pragma once

// 字形图集的打包器与逐字形排版：纯计算，不碰渲染器、不碰字体
// 货架式（shelf）布局，1 像素间隔防止抗锯齿边缘互相渗色

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string_view>
#include <vector>

class InkingGlyphAtlas {
public:
    // 图集里的一格字形
    struct Slot {
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        bool valid = false;  // false = 放不下了
    };

    static constexpr int kPadding = 1;

    explicit InkingGlyphAtlas(int size = 1024);

    int Size() const noexcept { return size_; }

    // 申请一块 width × height；尺寸非法或排不下返回 valid == false 的空槽
    Slot Insert(int width, int height);

    int SlotCount() const noexcept { return static_cast<int>(slots_.size()); }
    int ShelfCount() const noexcept { return static_cast<int>(shelves_.size()); }

    // 已用高度（最后一层的底边），剩多少空间的一个保守观测量
    int UsedHeight() const noexcept;
    // 已用面积 / 图集面积（含间隔，永远小于 1）
    double Occupancy() const noexcept;
    // 这一格和任何已分配的格子重叠吗
    bool OverlapsAny(const Slot& slot) const noexcept;

    void Reset();

    const std::vector<Slot>& Slots() const noexcept { return slots_; }

private:
    struct Shelf {
        int y = 0;
        int height = 0;
        int nextX = 0;
    };

    int size_ = 1024;
    std::vector<Shelf> shelves_{};
    std::vector<Slot> slots_{};
};

// 一个字形在行内的落点
struct InkingGlyphPlacement {
    std::size_t offset = 0;  // 在源串里的字节起点（码点边界上）
    std::size_t length = 0;  // 这个字形的字节长度（1~4）
    float x = 0.0f;          // 左边界
    float advance = 0.0f;    // 前进量：下一个字形的 x = x + advance
};

// 注入式测量：真实路径问字体，自检给假的
using InkingGlyphMeasure = std::function<float(std::string_view)>;

// 把一行文字排成一串字形落点；只处理一行，按码点切，不按字节
std::vector<InkingGlyphPlacement> InkingLayOutGlyphs(
    std::string_view text, float startX, const InkingGlyphMeasure& measure);
