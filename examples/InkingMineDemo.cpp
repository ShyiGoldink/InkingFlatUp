/*
 * InkingLayout Grid + InkingButton 扫雷小游戏（独立示例，不进库构建）。
 *
 * 用途：测试 Grid 布局自动排布、格子按钮随容器自动 resize、三态按钮与右键交互。
 *
 * 编译示例（Linux，仓库根目录，SDL3 走系统包）：
 *   g++ -std=c++20 -Iinclude $(pkg-config --cflags sdl3) \
 *     examples/InkingMineDemo.cpp -Lbuild/linux-debug/bin -l inking \
 *     $(pkg-config --libs sdl3) -o build/linux-debug/bin/inking_mine_demo
 *
 * 运行前提：exe 同目录要有 Asset/Font/LXGWWenKaiLite-Regular.ttf
 * （默认字体，资产 id 2，库里自动注册）。
 *
 * 玩法：
 * - 顶栏 4 个按钮（本身由 InkingLayout 横排）：4X4 / 5X5 / 8X8 切换棋盘，AGAIN 重开；
 *   键盘 1/2/3 切换、R 重开、Esc 退出。
 * - 棋盘容器是正方形并随窗口 resize 取可用区最小边，Grid N x N 均分内容区，
 *   格子 itemMode=Auto 自动撑满格子（窗口缩放时全部格子跟随变大小）。
 * - 左键揭开（首次点击后才布雷且避开首格，保证首点安全），0 自动泛洪揭开；
 * - 右键插旗/取消旗（Cell 覆盖 onPointerClick 接 Secondary，Primary 走 InkingButton 原链路）。
 * - 点到雷失败：红底爆炸格 + 全部雷揭示 + 错旗标 X；揭完全部安全格获胜。
 *
 * 无头自测：加参数 --self-test（软件渲染器 + 场景指针管线，不需要真窗口）。
 */

#include <SDL3/SDL.h>

#include <asset/InkingAssetManager.h>
#include <dataStruct/InkingAnchorData.h>
#include <layout/InkingLayout.h>
#include <prefab/InkingButton.h>
#include <scene/InkingScene.h>
#include <widget/InkingWidget.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <queue>
#include <random>
#include <string>
#include <vector>

namespace {

// ---------- HUD 点阵字体（5x7，不依赖 SDL_ttf） ----------
struct Glyph {
    char ch;
    std::array<std::uint8_t, 7> rows;
};

constexpr std::array<Glyph, 40> kGlyphs{{
    {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}},
    {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'5', {0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E}},
    {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
    {'7', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08}},
    {'8', {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E}},
    {'9', {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x02, 0x0C}},
    {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'B', {0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E}},
    {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
    {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
    {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
    {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
    {'G', {0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F}},
    {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
    {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    {'!', {0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
}};

void DrawRectPx(SDL_Renderer* r, float x, float y, float w, float h,
                std::uint8_t cr, std::uint8_t cg, std::uint8_t cb) {
    if (w <= 0.0f || h <= 0.0f) {
        return;
    }
    SDL_SetRenderDrawColor(r, cr, cg, cb, 255);
    const SDL_FRect rect{x, y, w, h};
    SDL_RenderFillRect(r, &rect);
}

void DrawText(SDL_Renderer* r, const std::string& text, float leftX, float topY,
              int scale, std::uint8_t cr, std::uint8_t cg, std::uint8_t cb) {
    float penX = leftX;
    for (char ch : text) {
        for (const Glyph& g : kGlyphs) {
            if (g.ch != ch) {
                continue;
            }
            for (int row = 0; row < 7; ++row) {
                for (int col = 0; col < 5; ++col) {
                    if ((g.rows[static_cast<std::size_t>(row)] >> (4 - col)) & 1u) {
                        DrawRectPx(r, penX + static_cast<float>(col * scale),
                                   topY + static_cast<float>(row * scale),
                                   static_cast<float>(scale), static_cast<float>(scale), cr, cg, cb);
                    }
                }
            }
            break;
        }
        penX += static_cast<float>(6 * scale);
    }
}

InkingAnchorData RectData(int w, int h) {
    InkingAnchorData d;
    d.width = w;
    d.height = h;
    return d;
}

// ---------- 扫雷核心数据 ----------
constexpr int kMaxCells = 64;  // 8x8 上限

enum class GameResult { Playing = 0, Won, Lost };

// 格子可视状态
enum class CellVis {
    Hidden = 0,   // 未揭开（主题三态色，有按钮感）
    Flag,         // 插旗（仍算未揭开）
    Revealed,     // 已揭开（平色 + 数字，无按钮感）
    Boom,         // 踩中的雷（红底白 *)
    MineShown,    // 失败后揭示的其他雷（深底白 *）
    WrongFlag,    // 失败后发现的错旗（红底黄 X）
};

// 数字 1-8 的经典配色（AARRGGBB）
std::uint32_t NumberColor(int n) {
    switch (n) {
        case 1: return 0xFF2E63E0u;
        case 2: return 0xFF1E9B3Eu;
        case 3: return 0xFFD63C32u;
        case 4: return 0xFF3A3AB4u;
        case 5: return 0xFF8C501Eu;
        case 6: return 0xFF009696u;
        case 7: return 0xFF2A2A2Au;
        case 8: return 0xFF787878u;
        default: return 0xFF2A2A2Au;
    }
}

// 持有 InkingLayout 的普通容器（排布后适配走 layoutDoneEvent 订阅，容器本体保持干净）
class LayoutContainer : public InkingWidget {
public:
    LayoutContainer(InkingWidget* parent, const InkingAnchorData& data, const InkingLayoutSpec& spec)
        : InkingWidget(parent, data, Tag::Void), _layout(*this, spec) {}
    InkingLayout& Layout() noexcept { return _layout; }

private:
    InkingLayout _layout;
};

// ---------- 扫雷格：InkingButton 派生，右键接插旗，外观按可视状态在钩子里刷 ----------
class Cell : public InkingButton {
public:
    Cell(InkingWidget* parent, const InkingButtonData& data, int index)
        : InkingButton(parent, data), _index(index) {}

    int Index() const noexcept { return _index; }
    CellVis Vis() const noexcept { return _vis; }
    int Adjacent() const noexcept { return _adjacent; }

    // 世界层在状态变化时调用这里；钩子三态只负责重刷外观
    void ApplyVisual(CellVis vis, int adjacent) {
        _vis = vis;
        _adjacent = adjacent;
        RefreshVisual();
    }

    std::function<void(int)> onActivate;   // 左键完整点击
    std::function<void(int)> onFlagToggle; // 右键完整点击

protected:
    void onStateNormal() override { RefreshVisual(); }
    void onStateHover() override { RefreshVisual(); }
    void onStatePressed() override { RefreshVisual(); }

    // Primary 完整点击链路终点：InkingButton::onClicked 虚钩子
    void onClicked() override {
        if (onActivate) {
            onActivate(_index);
        }
    }

    // Secondary 走插旗；Primary 保持 InkingButton 原点击链路（onClicked → clickedEvent）
    void onPointerClick(InkingPointerButton button, float x, float y) override {
        if (button == InkingPointerButton::Secondary) {
            if (onFlagToggle) {
                onFlagToggle(_index);
            }
            return;
        }
        InkingButton::onPointerClick(button, x, y);
    }

private:
    void RefreshVisual() {
        switch (_vis) {
            case CellVis::Hidden:
                // 0 = 跟随主题三态底色 / 文字色（保留按钮感）
                SetColor(0u);
                SetTextColor(0u);
                SetText("");
                break;
            case CellVis::Flag:
                SetColor(0u);
                SetTextColor(0xFFE0A030u);
                SetText("F");
                break;
            case CellVis::Revealed:
                // 已揭开：平色无按钮感，数字固定色（hover/press 钩子重刷也走这里，颜色不变）
                SetColor(0xFFD8D0C0u);
                SetTextColor(NumberColor(_adjacent));
                SetText(_adjacent > 0 ? std::to_string(_adjacent) : "");
                break;
            case CellVis::Boom:
                SetColor(0xFFD63C32u);
                SetTextColor(0xFFFFFFFFu);
                SetText("*");
                break;
            case CellVis::MineShown:
                SetColor(0xFF5A4632u);
                SetTextColor(0xFFF0E8D8u);
                SetText("*");
                break;
            case CellVis::WrongFlag:
                SetColor(0xFFD63C32u);
                SetTextColor(0xFFFFE060u);
                SetText("X");
                break;
        }
    }

    int _index = 0;
    CellVis _vis = CellVis::Hidden;
    int _adjacent = 0;
};

// ---------- 顶栏切换按钮：直接用 prefab InkingButton + SetClicked ----------
class MineScene : public InkingScene {
public:
    explicit MineScene(const InkingAnchorData& data) : InkingScene(nullptr, data) {}
    const std::string& GetSceneName() const noexcept override {
        static const std::string name = "MineDemoScene";
        return name;
    }
    void RenderTo(SDL_Renderer* r) { Render(r); }
};

class HudBar : public InkingWidget {
public:
    HudBar(InkingWidget* parent, const InkingAnchorData& data)
        : InkingWidget(parent, data, Tag::Void) {}
    std::string infoText;  // 左侧：模式 / 雷数 / 旗数
    std::string stateText; // 右侧：PLAYING / WON / LOST

    void SubmitToRenderer(SDL_Renderer* r, float absX, float absY) const override {
        const float w = static_cast<float>(GetWidth());
        const float h = static_cast<float>(GetHeight());
        DrawRectPx(r, absX, absY, w, h, 24, 31, 40);
        DrawRectPx(r, absX, absY + h - 2.0f, w, 2.0f, 82, 140, 220);
        DrawText(r, infoText, absX + 16.0f, absY + 15.0f, 2, 170, 215, 255);
        if (!stateText.empty()) {
            const float textW = static_cast<float>(stateText.size() * 12);
            DrawText(r, stateText, absX + w - textW - 16.0f, absY + 15.0f, 2, 255, 225, 130);
        }
    }
};

// ---------- 世界：游戏逻辑 + 布局组织 ----------
struct MineWorld {
    MineScene scene;
    HudBar hud;
    LayoutContainer topBar;
    std::array<std::unique_ptr<InkingButton>, 4> topButtons;
    LayoutContainer board;
    std::array<std::unique_ptr<Cell>, kMaxCells> cells;

    int size = 4;                  // 当前棋盘边长（4/5/8）
    int mineCount = 3;
    GameResult result = GameResult::Playing;
    bool firstClick = true;
    std::array<bool, kMaxCells> mine{};
    std::array<bool, kMaxCells> revealed{};
    std::array<int, kMaxCells> adjacent{};
    int revealedSafe = 0;
    int flagCount = 0;
    std::mt19937 rng{std::random_device{}()};

    MineWorld(int width, int height)
        : scene(RectData(width, height)),
          hud(&scene, RectData(width, 46)),
          topBar(&scene, RectData(width - 32, 44),
                 InkingLayoutSpec{.horizontalCount = 0,
                                  .verticalCount = 0,
                                  .mode = InkingLayoutMode::Horizontal,
                                  .fillMode = InkingLayoutFillMode::Strict,
                                  .horizontalGap = 10.0f,
                                  .verticalGap = 8.0f}),
          board(&scene, RectData(width - 32, height - 118),
                InkingLayoutSpec{.horizontalCount = size,
                                 .verticalCount = size,
                                 .mode = InkingLayoutMode::Grid,
                                 .fillMode = InkingLayoutFillMode::Strict,
                                 .horizontalGap = 4.0f,
                                 .verticalGap = 4.0f,
                                 .paddingLeft = 6.0f,
                                 .paddingTop = 6.0f,
                                 .paddingRight = 6.0f,
                                 .paddingBottom = 6.0f}) {
        hud.ChangeZIndex(50);

        // 顶栏按钮（Grid 之外的另一套线性布局，同屏两套布局）
        const char* labels[4] = {"4X4", "5X5", "8X8", "AGAIN"};
        for (int i = 0; i < 4; ++i) {
            InkingButtonData d;
            d.width = 130;
            d.height = 44;
            d.text = labels[i];
            d.fontSize = 18.0f;
            d.shape = InkingShapeSpec::RoundedRect(10.0f);
            d.layoutItemMode = InkingLayoutItemMode::Unchanged;
            topButtons[static_cast<std::size_t>(i)] = std::make_unique<InkingButton>(&topBar, d);
        }
        topButtons[0]->SetClicked([this]() { StartGame(4); });
        topButtons[1]->SetClicked([this]() { StartGame(5); });
        topButtons[2]->SetClicked([this]() { StartGame(8); });
        topButtons[3]->SetClicked([this]() { StartGame(size); });

        // 排布后适配：格子尺寸写回后按均分结果调字号（规格切换/窗口缩放都走这一条链）
        board.Layout().layoutDoneEvent.Subscribe([this]() { UpdateFontSize(); });

        // 64 个格子预创建：布局会跳过不可见子节点，切换棋盘只改可见数量与 Grid 规格
        for (int i = 0; i < kMaxCells; ++i) {
            InkingButtonData d;
            d.width = 40;
            d.height = 40;
            d.fontSize = 16.0f;
            d.shape = InkingShapeSpec::RoundedRect(6.0f);
            d.layoutItemMode = InkingLayoutItemMode::Auto;  // Grid 中撑满格子
            cells[static_cast<std::size_t>(i)] = std::make_unique<Cell>(&board, d, i);
            Cell* cell = cells[static_cast<std::size_t>(i)].get();
            cell->onActivate = [this](int index) { OnCellClick(index); };
            cell->onFlagToggle = [this](int index) { ToggleFlag(index); };
            if (i >= size * size) {
                cell->SetVisible(false);
            }
        }

        Resize(width, height);
        StartGame(4);
    }

    // ---- 开局 ----
    void StartGame(int n) {
        size = n;
        mineCount = n == 4 ? 3 : (n == 5 ? 5 : 10);
        result = GameResult::Playing;
        firstClick = true;
        revealedSafe = 0;
        flagCount = 0;
        mine.fill(false);
        revealed.fill(false);
        adjacent.fill(0);

        // Grid 规格 + 可见窗口：恰好 n*n 格参与排布
        InkingLayoutSpec spec = board.Layout().GetSpec();
        spec.horizontalCount = size;
        spec.verticalCount = size;
        board.Layout().SetSpec(spec);
        for (int i = 0; i < kMaxCells; ++i) {
            Cell* cell = cells[static_cast<std::size_t>(i)].get();
            cell->SetVisible(i < size * size);
            cell->ApplyVisual(CellVis::Hidden, 0);
        }
        scene.FlushLayouts();  // 写回后 board 的 layoutDoneEvent 自动调 UpdateFontSize
        UpdateHud();
    }

    // ---- 布雷：首点后才布，避开首格 ----
    void PlaceMines(int safeIndex) {
        std::vector<int> pool;
        pool.reserve(static_cast<std::size_t>(size * size - 1));
        for (int i = 0; i < size * size; ++i) {
            if (i != safeIndex) {
                pool.push_back(i);
            }
        }
        std::shuffle(pool.begin(), pool.end(), rng);
        for (int k = 0; k < mineCount && k < static_cast<int>(pool.size()); ++k) {
            mine[static_cast<std::size_t>(pool[static_cast<std::size_t>(k)])] = true;
        }
        for (int r = 0; r < size; ++r) {
            for (int c = 0; c < size; ++c) {
                int adj = 0;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (dr == 0 && dc == 0) {
                            continue;
                        }
                        const int rr = r + dr;
                        const int cc = c + dc;
                        if (rr >= 0 && rr < size && cc >= 0 && cc < size
                            && mine[static_cast<std::size_t>(rr * size + cc)]) {
                            ++adj;
                        }
                    }
                }
                adjacent[static_cast<std::size_t>(r * size + c)] = adj;
            }
        }
    }

    // ---- 左键揭开 ----
    void OnCellClick(int index) {
        if (result != GameResult::Playing || index >= size * size) {
            return;
        }
        Cell* cell = cells[static_cast<std::size_t>(index)].get();
        if (cell->Vis() == CellVis::Flag) {
            return;
        }
        if (firstClick) {
            PlaceMines(index);
            firstClick = false;
        }
        Reveal(index);
        UpdateHud();
    }

    void Reveal(int index) {
        if (index < 0 || index >= size * size) {
            return;
        }
        if (mine[static_cast<std::size_t>(index)]) {
            Lose(index);
            return;
        }
        // BFS 泛洪：0 自动展开邻居
        std::queue<int> pending;
        pending.push(index);
        while (!pending.empty()) {
            const int cur = pending.front();
            pending.pop();
            Cell* cell = cells[static_cast<std::size_t>(cur)].get();
            if (revealed[static_cast<std::size_t>(cur)] || cell->Vis() == CellVis::Flag
                || mine[static_cast<std::size_t>(cur)]) {
                continue;
            }
            revealed[static_cast<std::size_t>(cur)] = true;
            ++revealedSafe;
            cell->ApplyVisual(CellVis::Revealed, adjacent[static_cast<std::size_t>(cur)]);
            if (adjacent[static_cast<std::size_t>(cur)] == 0) {
                const int r = cur / size;
                const int c = cur % size;
                for (int dr = -1; dr <= 1; ++dr) {
                    for (int dc = -1; dc <= 1; ++dc) {
                        if (dr == 0 && dc == 0) {
                            continue;
                        }
                        const int rr = r + dr;
                        const int cc = c + dc;
                        if (rr >= 0 && rr < size && cc >= 0 && cc < size) {
                            pending.push(rr * size + cc);
                        }
                    }
                }
            }
        }
        if (revealedSafe == size * size - mineCount) {
            result = GameResult::Won;
        }
    }

    // ---- 右键插旗 ----
    void ToggleFlag(int index) {
        if (result != GameResult::Playing || index >= size * size) {
            return;
        }
        Cell* cell = cells[static_cast<std::size_t>(index)].get();
        if (cell->Vis() == CellVis::Hidden) {
            cell->ApplyVisual(CellVis::Flag, 0);
            ++flagCount;
        } else if (cell->Vis() == CellVis::Flag) {
            cell->ApplyVisual(CellVis::Hidden, 0);
            --flagCount;
        }
        UpdateHud();
    }

    void Lose(int boomIndex) {
        result = GameResult::Lost;
        for (int i = 0; i < size * size; ++i) {
            Cell* cell = cells[static_cast<std::size_t>(i)].get();
            const CellVis vis = cell->Vis();
            if (i == boomIndex) {
                cell->ApplyVisual(CellVis::Boom, 0);
            } else if (mine[static_cast<std::size_t>(i)]) {
                cell->ApplyVisual(CellVis::MineShown, 0);
            } else if (vis == CellVis::Flag) {
                cell->ApplyVisual(CellVis::WrongFlag, 0);
            }
        }
        UpdateHud();
    }

    bool IsMine(int index) const noexcept {
        return index >= 0 && index < kMaxCells && mine[static_cast<std::size_t>(index)];
    }

    void UpdateHud() {
        hud.infoText = std::to_string(size) + "X" + std::to_string(size)
            + "  MINES " + std::to_string(mineCount)
            + "  FLAGS " + std::to_string(flagCount);
        hud.stateText = result == GameResult::Playing ? "PLAYING"
            : (result == GameResult::Won ? "WON!" : "LOST");
        hud.MarkRepaintDirty();
    }

    // ---- 窗口 resize：棋盘取可用区最小边保持正方形，格子字号跟随格子尺寸 ----
    void Resize(int w, int h) {
        scene.Resize(w, h);
        hud.Resize(w, 46);
        topBar.Resize(w > 32 ? w - 32 : 0, 44);
        const int availW = w > 32 ? w - 32 : 0;
        const int availH = h > 118 ? h - 118 : 0;
        const int square = std::min(availW, availH);
        const int boardX = (w - square) / 2;
        const int boardY = 108 + std::max(0, (availH - square) / 2);
        board.Resize(square, square);
        board.ChangeOffset(static_cast<float>(boardX), static_cast<float>(boardY));
        // 字号不在这里手动追：布局脏由渲染前 sortDrawList→FlushLayouts 统一求解，
        // 写回后 board 的 layoutDoneEvent 自动调 UpdateFontSize
    }

    void UpdateFontSize() {
        const int square = board.GetWidth();
        const int cell = (square - 12 - (size - 1) * 4) / std::max(1, size);
        const float fontSize = std::clamp(static_cast<float>(cell) * 0.45f, 9.0f, 26.0f);
        for (auto& c : cells) {
            c->SetFontSize(fontSize);
        }
    }

    InkingWidget* NodeAt(float x, float y) {
        InkingHitResult r = scene.QueryHit(x, y);
        return r.kind == InkingHitKind::Block ? r.target : nullptr;
    }

    void Render(SDL_Renderer* r) { scene.RenderTo(r); }
};

// ---------- 无头自测 ----------
struct Px {
    int r = 0;
    int g = 0;
    int b = 0;
    int a = 0;
};

Px ReadPx(SDL_Surface* surface, int x, int y) {
    Uint8 r = 0, g = 0, b = 0, a = 0;
    SDL_ReadSurfacePixel(surface, x, y, &r, &g, &b, &a);
    return Px{r, g, b, a};
}

int g_failures = 0;

void Check(bool condition, const char* what, int line) {
    if (!condition) {
        std::fprintf(stderr, "self-test fail line %d: %s\n", line, what);
        ++g_failures;
    }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

bool NearColor(const Px& p, int r, int g, int b, int tol = 40) {
    return std::abs(p.r - r) <= tol && std::abs(p.g - g) <= tol && std::abs(p.b - b) <= tol;
}

// 软件渲染离屏画布（自测用，不需要真窗口）
struct Frame {
    SDL_Surface* surface = nullptr;
    SDL_Renderer* renderer = nullptr;
    explicit Frame(int w, int h) {
        surface = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ARGB8888);
        renderer = SDL_CreateSoftwareRenderer(surface);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderLogicalPresentation(renderer, w, h, SDL_LOGICAL_PRESENTATION_LETTERBOX);
    }
    ~Frame() {
        if (renderer != nullptr) {
            SDL_DestroyRenderer(renderer);
        }
        if (surface != nullptr) {
            SDL_DestroySurface(surface);
        }
    }
    SDL_Surface* Shot(MineWorld& world) {
        SDL_SetRenderDrawColor(renderer, 20, 26, 34, 255);
        SDL_RenderClear(renderer);
        world.Render(renderer);
        return SDL_RenderReadPixels(renderer, nullptr);
    }
};

int RunSelfTest() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    MineWorld world(720, 640);
    world.scene.SetActiveFromLibrary(true);
    world.scene.FlushLayouts();

    auto press = [&](float x, float y) {
        world.scene.SetPointerState(x, y, true, true);
        world.scene.DispatchPointer();
    };
    auto release = [&](float x, float y) {
        world.scene.SetPointerState(x, y, false, true);
        world.scene.DispatchPointer();
    };
    auto clickAt = [&](float x, float y) {
        press(x, y);
        release(x, y);
    };
    auto cellCenter = [&](int index) {
        Cell* c = world.cells[static_cast<std::size_t>(index)].get();
        return std::pair<float, float>{c->GetAbsX() + c->GetWidth() * 0.5f,
                                       c->GetAbsY() + c->GetHeight() * 0.5f};
    };
    auto visibleCount = [&]() {
        int n = 0;
        for (int i = 0; i < kMaxCells; ++i) {
            if (world.cells[static_cast<std::size_t>(i)]->IsVisible()) {
                ++n;
            }
        }
        return n;
    };

    // ---- 1. 初始 4x4：恰好 16 格可见、Grid 列优先对齐、格子等尺寸 ----
    CHECK(visibleCount() == 16);
    CHECK(world.board.GetWidth() == world.board.GetHeight());  // 棋盘正方形
    float w0 = 0.0f;
    for (int i = 0; i < 16; ++i) {
        Cell* c = world.cells[static_cast<std::size_t>(i)].get();
        if (i == 0) {
            w0 = c->GetWidth();
        }
        CHECK(std::fabs(c->GetWidth() - w0) < 0.01f);   // Grid 均分：全部等宽
        CHECK(std::fabs(c->GetHeight() - w0) < 0.01f);  // 等高
        if (i % 4 != 0) {  // 列优先：i 与 i-1 同列（同 x），相邻行
            CHECK(std::fabs(c->GetAbsX() - world.cells[static_cast<std::size_t>(i - 1)]->GetAbsX()) < 0.1f);
            CHECK(c->GetAbsY() > world.cells[static_cast<std::size_t>(i - 1)]->GetAbsY());
        }
        if (i >= 4) {  // i 与 i-4 同行（同 y），相邻列
            CHECK(std::fabs(c->GetAbsY() - world.cells[static_cast<std::size_t>(i - 4)]->GetAbsY()) < 0.1f);
            CHECK(c->GetAbsX() > world.cells[static_cast<std::size_t>(i - 4)]->GetAbsX());
        }
    }

    // ---- 2. 自动 resize：棋盘容器随窗口变小，格子全部跟随缩小且仍等尺寸 ----
    world.Resize(480, 400);
    world.scene.FlushLayouts();
    float w1 = world.cells[0]->GetWidth();
    CHECK(w1 < w0 - 10.0f);  // 明显变小
    for (int i = 1; i < 16; ++i) {
        CHECK(std::fabs(world.cells[static_cast<std::size_t>(i)]->GetWidth() - w1) < 0.01f);
    }
    // 字号由 board 的 layoutDoneEvent 订阅自动跟随（Resize 里没有手动调用）。
    // 480x400 的 4x4 字号 28.8 已顶到 clamp 上限 26，用更小的 360x300（约 17.5）才看得出跟随。
    const float fontSizeAt480 = world.cells[0]->GetData().fontSize;
    world.Resize(360, 300);
    world.scene.FlushLayouts();
    const float fontSizeAt360 = world.cells[0]->GetData().fontSize;
    CHECK(fontSizeAt360 < fontSizeAt480 - 1.0f);
    world.Resize(720, 640);
    world.scene.FlushLayouts();
    CHECK(world.cells[0]->GetWidth() > w1 + 10.0f);  // 放大还原
    CHECK(world.cells[0]->GetData().fontSize > fontSizeAt360 + 1.0f);  // 字号随格子还原（回顶格 26）

    // ---- 3. 首点安全 + 泛洪：走指针管线点击任意格，绝不爆雷 ----
    auto [cx, cy] = cellCenter(5);
    clickAt(cx, cy);
    CHECK(!world.firstClick);                       // 已布雷
    CHECK(world.result == GameResult::Playing);     // 首点安全
    CHECK(world.revealedSafe > 0);                  // 至少揭开了首格
    for (int i = 0; i < 16; ++i) {
        if (world.revealed[static_cast<std::size_t>(i)]) {
            CHECK(world.cells[static_cast<std::size_t>(i)]->Vis() == CellVis::Revealed);
        }
    }

    // ---- 4. 右键插旗 / 取消旗（管线 Secondary 按键）----
    int flagTarget = -1;
    for (int i = 0; i < 16; ++i) {
        if (!world.revealed[static_cast<std::size_t>(i)]) {
            flagTarget = i;
            break;
        }
    }
    CHECK(flagTarget >= 0);
    auto [fx, fy] = cellCenter(flagTarget);
    const auto secondaryDown = InkingPointerDownState{false, true};
    world.scene.SetPointerState(fx, fy, secondaryDown, true, InkingPointerSource::Mouse);
    world.scene.DispatchPointer();
    world.scene.SetPointerState(fx, fy, InkingPointerDownState{false, false}, true,
                                InkingPointerSource::Mouse);
    world.scene.DispatchPointer();
    CHECK(world.cells[static_cast<std::size_t>(flagTarget)]->Vis() == CellVis::Flag);
    CHECK(world.flagCount == 1);
    CHECK(world.hud.infoText.find("FLAGS 1") != std::string::npos);
    // 插旗格左键不揭开
    clickAt(fx, fy);
    CHECK(world.cells[static_cast<std::size_t>(flagTarget)]->Vis() == CellVis::Flag);
    // 再右键一次取消
    world.scene.SetPointerState(fx, fy, secondaryDown, true, InkingPointerSource::Mouse);
    world.scene.DispatchPointer();
    world.scene.SetPointerState(fx, fy, InkingPointerDownState{false, false}, true,
                                InkingPointerSource::Mouse);
    world.scene.DispatchPointer();
    CHECK(world.cells[static_cast<std::size_t>(flagTarget)]->Vis() == CellVis::Hidden);
    CHECK(world.flagCount == 0);

    // ---- 5. 胜利路径：揭完全部安全格 ----
    for (int i = 0; i < 16; ++i) {
        if (!world.IsMine(i) && !world.revealed[static_cast<std::size_t>(i)]) {
            world.Reveal(i);
        }
    }
    world.UpdateHud();  // 直接调 Reveal 不走 OnCellClick，HUD 手动刷一次
    CHECK(world.result == GameResult::Won);
    CHECK(world.hud.stateText == "WON!");
    // 胜利后点击无效（不再触发任何变化）
    const int safeBefore = world.revealedSafe;
    auto [wx, wy] = cellCenter(0);
    clickAt(wx, wy);
    CHECK(world.revealedSafe == safeBefore);

    // ---- 6. 失败路径：重开后直接踩雷 ----
    world.StartGame(4);
    CHECK(world.firstClick);
    // 首点别踩雷：先点 0 号完成布雷，再点一颗雷
    auto [sx, sy] = cellCenter(0);
    clickAt(sx, sy);
    CHECK(world.result == GameResult::Playing);
    int boomTarget = -1;
    for (int i = 0; i < 16; ++i) {
        if (world.IsMine(i)) {
            boomTarget = i;
            break;
        }
    }
    CHECK(boomTarget >= 0);
    auto [bx, by] = cellCenter(boomTarget);
    clickAt(bx, by);
    CHECK(world.result == GameResult::Lost);
    CHECK(world.hud.stateText == "LOST");
    CHECK(world.cells[static_cast<std::size_t>(boomTarget)]->Vis() == CellVis::Boom);
    // 全部雷已揭示、错旗标 X
    for (int i = 0; i < 16; ++i) {
        const CellVis vis = world.cells[static_cast<std::size_t>(i)]->Vis();
        if (world.IsMine(i) && i != boomTarget) {
            CHECK(vis == CellVis::MineShown);
        }
        CHECK(vis != CellVis::Flag);  // 失败后不存在旗（错旗变 WrongFlag）
    }
    // 失败后左键无效
    const auto snapshotVis = world.cells[0]->Vis();
    auto [ox, oy] = cellCenter(0);
    clickAt(ox, oy);
    CHECK(world.cells[0]->Vis() == snapshotVis);

    // ---- 7. 切 5x5 / 8x8：可见格数量与等尺寸，字号跟随 ----
    world.StartGame(5);
    CHECK(visibleCount() == 25);
    CHECK(world.mineCount == 5);
    float w5 = world.cells[0]->GetWidth();
    for (int i = 1; i < 25; ++i) {
        CHECK(std::fabs(world.cells[static_cast<std::size_t>(i)]->GetWidth() - w5) < 0.01f);
    }
    // 5x5 格子应比 4x4 小（Grid 均分同一棋盘容器）
    CHECK(w5 < w0);
    world.StartGame(8);
    CHECK(visibleCount() == 64);
    CHECK(world.mineCount == 10);
    float w8 = world.cells[0]->GetWidth();
    for (int i = 1; i < 64; ++i) {
        CHECK(std::fabs(world.cells[static_cast<std::size_t>(i)]->GetWidth() - w8) < 0.01f);
    }
    CHECK(w8 < w5);
    // 隐藏格不参与命中：8x8 下点 16 号格（可见）能命中，不可见格区域（棋盘外）返回空
    auto [tx, ty] = cellCenter(63);
    CHECK(world.NodeAt(tx, ty) != nullptr);

    // ---- 8. 顶栏按钮切换：走管线点 4X4 按钮 ----
    auto [bx4, by4] = std::pair<float, float>{
        world.topButtons[0]->GetAbsX() + world.topButtons[0]->GetWidth() * 0.5f,
        world.topButtons[0]->GetAbsY() + world.topButtons[0]->GetHeight() * 0.5f};
    clickAt(bx4, by4);
    CHECK(visibleCount() == 16);
    CHECK(world.size == 4);
    CHECK(world.result == GameResult::Playing);

    // ---- 9. 像素抽检：胜利后再开一局，揭开格应是平色（非主题按钮色）----
    world.StartGame(4);
    auto [px, py] = cellCenter(7);
    clickAt(px, py);
    CHECK(world.result == GameResult::Playing);
    if (world.revealed[7]) {
        Frame frame(720, 640);
        SDL_Surface* shot = frame.Shot(world);
        CHECK(shot != nullptr);
        // 采样点取格子左上内侧，避开居中数字笔画
        Cell* c7 = world.cells[7].get();
        const int sx = static_cast<int>(c7->GetAbsX() + c7->GetWidth() * 0.15f);
        const int sy = static_cast<int>(c7->GetAbsY() + c7->GetHeight() * 0.15f);
        const Px corner = ReadPx(shot, sx, sy);
        if (world.cells[7]->Vis() == CellVis::Revealed) {
            CHECK(NearColor(corner, 216, 208, 192));
        } else {
            CHECK(corner.r + corner.g + corner.b < 500);  // 主题深色按钮
        }
        SDL_DestroySurface(shot);
    }

    SDL_Quit();
    if (g_failures == 0) {
        std::printf("self-test OK: grid layout 4x4/5x5/8x8 + auto cell resize + first-click safe"
                    " + flood reveal + right-click flag + win/lose + top bar switching all pass\n");
        return 0;
    }
    std::printf("self-test FAILURES=%d\n", g_failures);
    return 1;
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "--self-test") {
            return RunSelfTest();
        }
    }

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow("Inking Mine Demo - Grid Layout Auto Resize",
                                          720, 640, SDL_WINDOW_RESIZABLE);
    if (window == nullptr) {
        std::printf("CreateWindow failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_Renderer* renderer = SDL_CreateRenderer(window, "software");
    if (renderer == nullptr) {
        renderer = SDL_CreateRenderer(window, nullptr);
    }
    if (renderer == nullptr) {
        std::printf("CreateRenderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 2;
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    SDL_RaiseWindow(window);
    SDL_ShowWindow(window);
    std::printf("window shown, driver=%s, renderer=%s (left=reveal, right=flag, keys 1/2/3 size, R restart)\n",
                SDL_GetCurrentVideoDriver(), SDL_GetRendererName(renderer));
    std::fflush(stdout);

    {
        MineWorld world(720, 640);
        world.scene.FlushLayouts();
        world.scene.SetActiveFromLibrary(true);

        bool running = true;
        bool pointerInside = true;
        float lastMs = static_cast<float>(SDL_GetTicks());
        while (running) {
            const float nowMs = static_cast<float>(SDL_GetTicks());
            const float deltaSeconds = (nowMs - lastMs) / 1000.0f;
            lastMs = nowMs;

            int winW = 720;
            int winH = 640;
            SDL_GetWindowSize(window, &winW, &winH);
            int outW = winW;
            int outH = winH;
            SDL_GetRenderOutputSize(renderer, &outW, &outH);
            const float scaleX = winW > 0 ? static_cast<float>(outW) / static_cast<float>(winW) : 1.0f;
            const float scaleY = winH > 0 ? static_cast<float>(outH) / static_cast<float>(winH) : 1.0f;
            world.Resize(outW, outH);

            SDL_Event ev{};
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (ev.type == SDL_EVENT_WINDOW_MOUSE_ENTER) {
                    pointerInside = true;
                } else if (ev.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                    pointerInside = false;
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                    const SDL_Keycode k = ev.key.key;
                    if (k == SDLK_ESCAPE) {
                        running = false;
                    } else if (k == SDLK_1 || k == SDLK_KP_1) {
                        world.StartGame(4);
                    } else if (k == SDLK_2 || k == SDLK_KP_2) {
                        world.StartGame(5);
                    } else if (k == SDLK_3 || k == SDLK_KP_3) {
                        world.StartGame(8);
                    } else if (k == SDLK_R) {
                        world.StartGame(world.size);
                    }
                }
            }

            // 指针管线：轮询鼠标（含右键）→ 场景派发
            float mx = 0.0f;
            float my = 0.0f;
            const SDL_MouseButtonFlags mask = SDL_GetMouseState(&mx, &my);
            const InkingPointerDownState down{(mask & SDL_BUTTON_LMASK) != 0u,
                                              (mask & SDL_BUTTON_RMASK) != 0u};
            world.scene.SetPointerState(mx * scaleX, my * scaleY, down, pointerInside,
                                        InkingPointerSource::Mouse);
            world.scene.DispatchPointer();

            world.scene.TickFrame(deltaSeconds);

            SDL_SetRenderDrawColor(renderer, 20, 26, 34, 255);
            SDL_RenderClear(renderer);
            world.Render(renderer);
            SDL_RenderPresent(renderer);
            SDL_Delay(16);
        }
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
