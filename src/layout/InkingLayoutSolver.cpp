#include <layout/InkingLayoutSolver.h>

#include <algorithm>
#include <cmath>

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

// 在一行（横向）或一列（纵向）内排布给定下标的子集：自动项平分剩余主轴空间，其余项保持自然尺寸。
void PlaceLine(const InkingLayoutSpec& spec, bool horizontal, float parentMain,
               const std::vector<int>& line, float crossPos,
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

    float cursor = 0.0f;
    for (int idx : line) {
        const InkingLayoutItemInput& item = items[static_cast<std::size_t>(idx)];
        const bool isAuto = item.itemMode == InkingLayoutItemMode::Auto;
        const int mainSize = isAuto
            ? RoundDimension(perAuto, InkingLayoutLimit::minSize)
            : RoundDimension(NaturalMain(item, horizontal), 0);
        const int crossSize = RoundDimension(NaturalCross(item, horizontal), 0);
        const int mainPos = RoundPosition(cursor);
        const int crossRounded = RoundPosition(crossPos);

        InkingLayoutItemOutput& dst = out[static_cast<std::size_t>(idx)];
        if (horizontal) {
            dst = InkingLayoutItemOutput{mainPos, crossRounded, mainSize, crossSize};
        } else {
            dst = InkingLayoutItemOutput{crossRounded, mainPos, crossSize, mainSize};
        }
        // 用取整后的尺寸推进游标：即使 2px 夹取下也不会互相重叠，间距恒等于 mainGap。
        cursor += static_cast<float>(mainSize) + mainGap;
    }
}

void SolveLinear(const InkingLayoutSpec& spec, bool horizontal, float pw, float ph,
                 const std::vector<InkingLayoutItemInput>& items,
                 std::vector<InkingLayoutItemOutput>& out) {
    const int n = static_cast<int>(items.size());
    if (n <= 0) {
        return;
    }
    const float parentMain = horizontal ? pw : ph;
    const float mainGap = MainGap(spec, horizontal);
    const float crossGap = CrossGap(spec, horizontal);

    if (spec.fillMode == InkingLayoutFillMode::Strict) {
        // 严格：不换行不换列，全部直接子节点塞进唯一一排/一列（数量参数在严格下不关心）。
        std::vector<int> line;
        line.reserve(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            line.push_back(i);
        }
        PlaceLine(spec, horizontal, parentMain, line, 0.0f, items, out);
        return;
    }

    // 自动：先分行/分列，再在每行/列内分配尺寸。
    std::vector<std::vector<int>> lines;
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

    float crossCursor = 0.0f;
    for (const std::vector<int>& line : lines) {
        float lineCrossMax = 0.0f;
        for (int idx : line) {
            lineCrossMax = std::max(lineCrossMax,
                                    NaturalCross(items[static_cast<std::size_t>(idx)], horizontal));
        }
        PlaceLine(spec, horizontal, parentMain, line, crossCursor, items, out);
        const int lineCrossInt = RoundDimension(lineCrossMax, 0);
        crossCursor += static_cast<float>(lineCrossInt) + crossGap;
    }
}

void SolveGrid(const InkingLayoutSpec& spec, float pw, float ph,
               const std::vector<InkingLayoutItemInput>& items,
               std::vector<InkingLayoutItemOutput>& out) {
    const int n = static_cast<int>(items.size());
    if (n <= 0) {
        return;
    }
    const float hGap = spec.horizontalGap;
    const float vGap = spec.verticalGap;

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
        // 子组件靠格子左上角（cx, cy），不居中。
        out[static_cast<std::size_t>(k)] = InkingLayoutItemOutput{RoundPosition(cx), RoundPosition(cy), w, h};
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
    if (spec.mode == InkingLayoutMode::Grid) {
        SolveGrid(spec, pw, ph, items, out);
    } else {
        SolveLinear(spec, spec.mode == InkingLayoutMode::Horizontal, pw, ph, items, out);
    }
    return out;
}

}  // namespace inking_layout
