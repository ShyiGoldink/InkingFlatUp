#include <layout/InkingLayoutSolver.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace inking_layout {
namespace {

constexpr float kMinAutoSize = static_cast<float>(InkingLayoutLimit::minSize);

float NonNegative(float v) noexcept {
    return v > 0.0f ? v : 0.0f;
}

// 尺寸夹取并四舍五入到设计整数：minValue=2 用于自动尺寸，0 用于“不改变大小”的自然尺寸。
int RoundDimension(float value, int minValue) noexcept {
    const float floored = value < static_cast<float>(minValue)
        ? static_cast<float>(minValue) : value;
    if (floored >= 1.0e9f) {
        return 1000000000;  // 防极端 float 转 int 溢出（UB）
    }
    const int rounded = static_cast<int>(std::lround(floored));
    return rounded < minValue ? minValue : rounded;
}

int RoundPosition(float value) noexcept {
    if (value >= 1.0e9f) {
        return 1000000000;
    }
    if (value <= -1.0e9f) {
        return -1000000000;
    }
    return static_cast<int>(std::lround(value));
}

float MainGap(const InkingLayoutSpec& spec, bool horizontal) noexcept {
    return horizontal ? spec.horizontalGap : spec.verticalGap;
}

float CrossGap(const InkingLayoutSpec& spec, bool horizontal) noexcept {
    return horizontal ? spec.verticalGap : spec.horizontalGap;
}

float NaturalMain(const InkingLayoutItemInput& item, bool horizontal) noexcept {
    return NonNegative(horizontal ? item.naturalWidth : item.naturalHeight);
}

float NaturalCross(const InkingLayoutItemInput& item, bool horizontal) noexcept {
    return NonNegative(horizontal ? item.naturalHeight : item.naturalWidth);
}

// 对齐比例：起始 0、居中 0.5、末尾 1
float AlignHFraction(InkingLayoutAlignH align) noexcept {
    switch (align) {
        case InkingLayoutAlignH::Center:
            return 0.5f;
        case InkingLayoutAlignH::Right:
            return 1.0f;
        case InkingLayoutAlignH::Left:
        default:
            return 0.0f;
    }
}

float AlignVFraction(InkingLayoutAlignV align) noexcept {
    switch (align) {
        case InkingLayoutAlignV::Center:
            return 0.5f;
        case InkingLayoutAlignV::Bottom:
            return 1.0f;
        case InkingLayoutAlignV::Top:
        default:
            return 0.0f;
    }
}

// 内容区：容器去掉四边内边距后的矩形（负留白按 0，剩余不足按 0），坐标相对容器左上角
struct ContentBox {
    float left = 0.0f;
    float top = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

ContentBox ContentOf(const InkingLayoutSpec& spec, float pw, float ph) noexcept {
    const float left = NonNegative(spec.paddingLeft);
    const float top = NonNegative(spec.paddingTop);
    const float right = NonNegative(spec.paddingRight);
    const float bottom = NonNegative(spec.paddingBottom);
    return ContentBox{left, top, NonNegative(pw - left - right),
                      NonNegative(ph - top - bottom)};
}

// 在一行（横向）或一列（纵向）内排布给定下标子集：
// - 主轴：自动项平分剩余主轴空间，固定项保持自然尺寸；没有自动项时整组按 mainAlign 对齐；
// - 交叉轴：每项在行/列交叉跨度内按 crossAlign 对齐（如行高 24 里 16 高的文字垂直居中）。
void PlaceLine(const InkingLayoutSpec& spec, bool horizontal, float parentMain,
               float mainAlign, float crossAlign, int lineCrossExtent, int crossStart,
               const std::vector<int>& line,
               const std::vector<InkingLayoutItemInput>& items,
               std::vector<InkingLayoutItemOutput>& out) {
    const int count = static_cast<int>(line.size());
    if (count <= 0) {
        return;
    }

    float fixedMainSum = 0.0f;
    int autoCount = 0;
    for (int idx : line) {
        if (items[static_cast<std::size_t>(idx)].itemMode == InkingLayoutItemMode::Auto) {
            ++autoCount;
        } else {
            fixedMainSum += NaturalMain(items[static_cast<std::size_t>(idx)], horizontal);
        }
    }

    const float mainGap = MainGap(spec, horizontal);
    const float gaps = mainGap * static_cast<float>(count - 1);
    const float remaining = parentMain - fixedMainSum - gaps;
    const float perAuto = autoCount > 0 ? remaining / static_cast<float>(autoCount) : 0.0f;

    // 第一遍定主轴尺寸（取整）与整组总长，第二遍按对齐偏移摆位
    std::vector<int> mainSizes(line.size());
    float usedMain = gaps;
    for (std::size_t k = 0; k < line.size(); ++k) {
        const InkingLayoutItemInput& item = items[static_cast<std::size_t>(line[k])];
        const bool isAuto = item.itemMode == InkingLayoutItemMode::Auto;
        const int mainSize = isAuto
            ? RoundDimension(perAuto, InkingLayoutLimit::minSize)
            : RoundDimension(NaturalMain(item, horizontal), 0);
        mainSizes[k] = mainSize;
        usedMain += static_cast<float>(mainSize);
    }
    // 有自动项时它们已吃满主轴（只剩余数取整差），不再平移；
    // 全是固定项时整组平移。居中/末尾对齐在内容溢出时会产生负偏移，由容器裁剪负责。
    const float mainOffset = autoCount > 0 ? 0.0f : (parentMain - usedMain) * mainAlign;

    float cursor = mainOffset;
    for (std::size_t k = 0; k < line.size(); ++k) {
        const int idx = line[k];
        const InkingLayoutItemInput& item = items[static_cast<std::size_t>(idx)];
        const int mainSize = mainSizes[k];
        const int crossSize = RoundDimension(NaturalCross(item, horizontal), 0);
        const int mainPos = RoundPosition(cursor);
        const int crossPos = crossStart
            + RoundPosition(static_cast<float>(lineCrossExtent - crossSize) * crossAlign);

        InkingLayoutItemOutput& dst = out[static_cast<std::size_t>(idx)];
        if (horizontal) {
            dst = InkingLayoutItemOutput{mainPos, crossPos, mainSize, crossSize};
        } else {
            dst = InkingLayoutItemOutput{crossPos, mainPos, crossSize, mainSize};
        }
        // 用取整后的尺寸推进游标：即使 2px 夹取下也不会互相重叠，间距恒等于 mainGap。
        cursor += static_cast<float>(mainSize) + mainGap;
    }
}

void SolveLinear(const InkingLayoutSpec& spec, bool horizontal, const ContentBox& box,
                 const std::vector<InkingLayoutItemInput>& items,
                 std::vector<InkingLayoutItemOutput>& out) {
    const int n = static_cast<int>(items.size());
    if (n <= 0) {
        return;
    }
    const float parentMain = horizontal ? box.width : box.height;
    const float parentCross = horizontal ? box.height : box.width;
    const float mainGap = MainGap(spec, horizontal);
    const float crossGap = CrossGap(spec, horizontal);
    // 主轴用主轴方向的对齐，交叉轴用交叉方向的对齐：
    // 横向排布时主轴=水平(horizontalAlign)、交叉轴=垂直(verticalAlign)；纵向反之。
    const float mainAlign = horizontal ? AlignHFraction(spec.horizontalAlign)
                                       : AlignVFraction(spec.verticalAlign);
    const float crossAlign = horizontal ? AlignVFraction(spec.verticalAlign)
                                        : AlignHFraction(spec.horizontalAlign);

    // 先分行/分列（顺序同 items）
    std::vector<std::vector<int>> lines;
    if (spec.fillMode == InkingLayoutFillMode::Strict) {
        // 严格：不换行不换列，全部直接子节点塞进唯一一排/一列（数量参数在严格下不关心）。
        std::vector<int> line(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            line[static_cast<std::size_t>(i)] = i;
        }
        lines.push_back(std::move(line));
    } else {
        std::vector<int> current;
        const int countLimit = horizontal ? spec.horizontalCount : spec.verticalCount;
        if (countLimit > 0) {
            for (int i = 0; i < n; ++i) {
                current.push_back(i);
                if (static_cast<int>(current.size()) >= countLimit) {
                    lines.push_back(std::move(current));
                    current.clear();
                }
            }
        } else {
            // 数量填 0（不关心）：先用自然主轴尺寸和主轴空隙试排，一行放不下的放到下一行；
            // 不能按“拉满后的宽度”去分行，否则第 1 个自动项拉满父宽会把其余项全挤到下一行。
            float used = 0.0f;
            for (int i = 0; i < n; ++i) {
                const float nat = NaturalMain(items[static_cast<std::size_t>(i)], horizontal);
                const float need = (current.empty() ? 0.0f : mainGap) + nat;
                if (!current.empty() && used + need > parentMain) {
                    lines.push_back(std::move(current));
                    current.clear();
                    used = 0.0f;
                }
                current.push_back(i);
                used += (current.size() == 1 ? 0.0f : mainGap) + nat;
            }
        }
        if (!current.empty()) {
            lines.push_back(std::move(current));
        }
    }

    // 每排交叉跨度（取整）与整块交叉总长；整块在交叉轴按 crossAlign 对齐
    std::vector<int> lineCross(lines.size(), 0);
    float totalCross = 0.0f;
    for (std::size_t l = 0; l < lines.size(); ++l) {
        float maxCross = 0.0f;
        for (int idx : lines[l]) {
            maxCross = std::max(maxCross,
                                NaturalCross(items[static_cast<std::size_t>(idx)], horizontal));
        }
        lineCross[l] = RoundDimension(maxCross, 0);
        totalCross += static_cast<float>(lineCross[l]);
        if (l + 1 < lines.size()) {
            totalCross += crossGap;
        }
    }

    float crossCursor = (parentCross - totalCross) * crossAlign;
    for (std::size_t l = 0; l < lines.size(); ++l) {
        PlaceLine(spec, horizontal, parentMain, mainAlign, crossAlign,
                  lineCross[l], RoundPosition(crossCursor), lines[l], items, out);
        crossCursor += static_cast<float>(lineCross[l]) + crossGap;
    }
}

void SolveGrid(const InkingLayoutSpec& spec, const ContentBox& box,
               const std::vector<InkingLayoutItemInput>& items,
               std::vector<InkingLayoutItemOutput>& out) {
    const int n = static_cast<int>(items.size());
    if (n <= 0) {
        return;
    }
    const float hGap = spec.horizontalGap;
    const float vGap = spec.verticalGap;
    const float pw = box.width;
    const float ph = box.height;

    // 可见窗口 C 列 × R 行：非零听参数，填 0（不关心）按第一个孩子的自然尺寸推算窗口，且不超过孩子数。
    int cols = spec.horizontalCount;
    if (cols <= 0) {
        const float denomW = NonNegative(items[0].naturalWidth) + hGap;
        float rawC = denomW > 0.0f ? (pw + hGap) / denomW : 1.0f;
        cols = rawC >= 1.0f ? static_cast<int>(std::floor(rawC)) : 1;
        cols = std::max(1, std::min(cols, n));
    }

    int rows = spec.verticalCount;
    if (rows <= 0) {
        const float denomH = NonNegative(items[0].naturalHeight) + vGap;
        float rawR = denomH > 0.0f ? (ph + vGap) / denomH : 1.0f;
        rows = rawR >= 1.0f ? static_cast<int>(std::floor(rawR)) : 1;
        rows = std::max(1, std::min(rows, n));
    }

    // 格子宽高按可见窗口均分（甲），最小 2px。
    float cellW = (pw - static_cast<float>(cols - 1) * hGap) / static_cast<float>(cols);
    float cellH = (ph - static_cast<float>(rows - 1) * vGap) / static_cast<float>(rows);
    cellW = std::max(kMinAutoSize, cellW);
    cellH = std::max(kMinAutoSize, cellH);

    const float alignH = AlignHFraction(spec.horizontalAlign);
    const float alignV = AlignVFraction(spec.verticalAlign);

    for (int k = 0; k < n; ++k) {
        // B（列优先）：每列塞 R 个再进下一列。第 C 列（0 基）之后自然落在可见窗口右侧框外，
        // 格宽格高与窗口内完全一致；父容器开裁剪后不可见也不可点。
        const int col = k / rows;
        const int row = k % rows;
        const float cx = static_cast<float>(col) * (cellW + hGap);
        const float cy = static_cast<float>(row) * (cellH + vGap);

        const InkingLayoutItemInput& item = items[static_cast<std::size_t>(k)];
        const bool isAuto = item.itemMode == InkingLayoutItemMode::Auto;
        const int w = isAuto
            ? RoundDimension(cellW, InkingLayoutLimit::minSize)
            : RoundDimension(NonNegative(item.naturalWidth), 0);
        const int h = isAuto
            ? RoundDimension(cellH, InkingLayoutLimit::minSize)
            : RoundDimension(NonNegative(item.naturalHeight), 0);
        // Auto 撑满格子不挪；固定尺寸项在格子里按水平/垂直对齐
        const float alignedX = isAuto ? cx : cx + (cellW - static_cast<float>(w)) * alignH;
        const float alignedY = isAuto ? cy : cy + (cellH - static_cast<float>(h)) * alignV;
        out[static_cast<std::size_t>(k)] =
            InkingLayoutItemOutput{RoundPosition(alignedX), RoundPosition(alignedY), w, h};
    }
}

}  // namespace

std::vector<InkingLayoutItemOutput> Solve(const InkingLayoutSpec& spec,
                                          int containerWidth,
                                          int containerHeight,
                                          const std::vector<InkingLayoutItemInput>& items) {
    std::vector<InkingLayoutItemOutput> out(items.size());
    if (items.empty()) {
        return out;
    }
    const float pw = NonNegative(static_cast<float>(containerWidth));
    const float ph = NonNegative(static_cast<float>(containerHeight));
    const ContentBox box = ContentOf(spec, pw, ph);
    if (spec.mode == InkingLayoutMode::Grid) {
        SolveGrid(spec, box, items, out);
    } else {
        SolveLinear(spec, spec.mode == InkingLayoutMode::Horizontal, box, items, out);
    }
    // 内容区原点偏移（内边距）：把相对内容区的矩形平移回相对容器左上角
    for (InkingLayoutItemOutput& rect : out) {
        rect.x = RoundPosition(static_cast<float>(rect.x) + box.left);
        rect.y = RoundPosition(static_cast<float>(rect.y) + box.top);
    }
    return out;
}

}  // namespace inking_layout
