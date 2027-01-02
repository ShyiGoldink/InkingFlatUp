/*
 * InkingLayout + InkingButton 可视化测试窗口（独立示例，不进库构建）。
 *
 * 编译示例（Linux，仓库根目录）：
 *   g++ -std=c++20 -Iinclude \
 *     -isystem <SDL3 include-revision> -isystem <SDL3 include-config> \
 *     examples/InkingButtonDemo.cpp -Lbuild/linux-debug/bin -l inking \
 *     -L<libSDL3 目录> -lSDL3 -o build/linux-debug/bin/inking_button_demo
 *
 * 运行前提：exe 同目录要有 Asset/（资产根 = <exe>/Asset，由 InkingConfig 配置）：
 *   Asset/Font/LXGWWenKaiLite-Regular.ttf   默认字体（资产 id 2，库里自动注册）
 *   Asset/Button/StateAtlas.png             三态图集（examples/GenStateAtlas.py 生成）
 * 图集登记（本示例手动注册，模拟业务接入）：
 *   id 10 = 图集页；id 11/12/13 = 常态/悬停/按下三帧子图（各 128x48）。
 *
 * 窗口内交互：
 * - 直接点击顶部 5 个排列按钮（ModeChip）切换排列：横严 / 横自(每排3个) / 网格4x2 / 网格3x2(多余裁剪) / 竖严；
 *   这一排排列按钮本身也由一个 InkingLayout 排布（两套布局同屏）。
 * - 下方 8 个按钮是 prefab InkingButton 的派生类（DemoButton）：默认外观走 InkingConfig
 *   三态主题色；示例在 onStateNormal/onStateHover/onStatePressed 钩子里自己换图集子图并改
 *   文字颜色（离开由 onStateNormal 恢复），不需要每帧同步。点击后文字变 "HIT n" 并累加计数。
 * - 键盘数字 1-5、小键盘 1-5 或 F1-F5（不受中文输入法影响）也可切换排列；R 重置计数；Esc/关窗退出。
 * - 拖动窗口改变大小可看按钮随容器实时重排。
 *
 * 无头自测：加参数 --self-test。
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
#include <string>
#include <vector>

namespace {

// ---------- 图集资产编号（0 保留，1/2 被 Golden 注册表占用） ----------
constexpr std::uint32_t kAtlasPageId = 10;     // 图集页 Button/StateAtlas.png
constexpr std::uint32_t kBtnAtlasNormal = 11;  // 子图：常态帧  (0,0,128,48)
constexpr std::uint32_t kBtnAtlasHover = 12;   // 子图：悬停帧  (128,0,128,48)
constexpr std::uint32_t kBtnAtlasPressed = 13; // 子图：按下帧  (256,0,128,48)
constexpr int kAtlasFrameW = 128;
constexpr int kAtlasFrameH = 48;

// 5x7 点阵字体：不依赖 SDL_ttf / 系统字体文件（HUD 与 ModeChip 自绘用）。
struct Glyph {
    char ch;
    std::array<std::uint8_t, 7> rows;
};

constexpr std::array<Glyph, 42> kGlyphs{{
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
    {'J', {0x07, 0x02, 0x02, 0x02, 0x02, 0x12, 0x0C}},
    {'K', {0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11}},
    {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
    {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
    {'N', {0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11}},
    {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'Q', {0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D}},
    {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
    {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
    {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'V', {0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04}},
    {'W', {0x11, 0x11, 0x11, 0x15, 0x15, 0x15, 0x0A}},
    {'X', {0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11}},
    {'Y', {0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04}},
    {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
    {':', {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}},
    {'.', {0x00, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00}},
    {'/', {0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10}},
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

void DrawText(SDL_Renderer* r, const std::string& text, float centerX, float topY,
              int scale, std::uint8_t cr, std::uint8_t cg, std::uint8_t cb) {
    const float totalW = static_cast<float>(text.size() * 6 * scale) - static_cast<float>(scale);
    float penX = centerX - totalW * 0.5f;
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

// 共用卡片绘制：填充色 + 四边边框 + 上下两行文字（ModeChip/HudBar 自绘，点阵字体 5x7 清晰）。
void DrawCard(SDL_Renderer* r, float x, float y, float w, float h, std::uint8_t cr,
              std::uint8_t cg, std::uint8_t cb, bool brightBorder,
              const std::string& line1, const std::string& line2, int scale) {
    DrawRectPx(r, x + 2.0f, y + 3.0f, w, h, 18, 24, 30);
    DrawRectPx(r, x, y, w, h, cr, cg, cb);
    const float bt = brightBorder ? 3.0f : 1.5f;
    const std::uint8_t br = brightBorder ? 255 : 140;
    const std::uint8_t bg = brightBorder ? 255 : 170;
    const std::uint8_t bb = brightBorder ? 255 : 195;
    DrawRectPx(r, x, y, w, bt, br, bg, bb);
    DrawRectPx(r, x, y + h - bt, w, bt, br, bg, bb);
    DrawRectPx(r, x, y, bt, h, br, bg, bb);
    DrawRectPx(r, x + w - bt, y, bt, h, br, bg, bb);
    DrawText(r, line1, x + w * 0.5f, y + h * 0.18f, scale, 255, 255, 255);
    if (!line2.empty()) {
        DrawText(r, line2, x + w * 0.5f, y + h * 0.56f, scale, 225, 245, 255);
    }
}

InkingAnchorData RectData(int w, int h) {
    InkingAnchorData d;
    d.width = w;
    d.height = h;
    return d;
}

enum class DemoMode { HStrict = 0, HAuto, Grid4x2, Grid3x2, VStrict };
constexpr int kModeCount = 5;

// ---------- 图集登记：页 + 三帧子图，进程内只登记一次 ----------
void RegisterDemoAssets() {
    static bool done = false;
    if (done) {
        return;
    }
    done = true;
    InkingAssetManager& assets = InkingAssetManager::Instance();
    assets.RegisterAsset(InkingAssetEntry{kAtlasPageId, "Button/StateAtlas.png",
                                          "InkingButton 三态图集页（128x48 x3 帧）"});
    // 子图条目：name 仅作唯一逻辑名，真实像素来自 atlasAssetId 页的 atlasX/Y/W/H 矩形
    assets.RegisterAsset(InkingAssetEntry{kBtnAtlasNormal, "btn.state.normal", "常态帧",
                                          kAtlasPageId, 0, 0, kAtlasFrameW, kAtlasFrameH});
    assets.RegisterAsset(InkingAssetEntry{kBtnAtlasHover, "btn.state.hover", "悬停帧",
                                          kAtlasPageId, kAtlasFrameW, 0, kAtlasFrameW, kAtlasFrameH});
    assets.RegisterAsset(InkingAssetEntry{kBtnAtlasPressed, "btn.state.pressed", "按下帧",
                                          kAtlasPageId, kAtlasFrameW * 2, 0, kAtlasFrameW, kAtlasFrameH});
}

// ---------- 顶部的排列切换按钮：点一下就 SetMode，本身也是被 InkingLayout 排布的子节点 ----------
// 纯 InkingWidget 要接指针管线，需自己多继承 InkingPointerHandler（派发端 dynamic_cast 找它）
class ModeChip : public InkingWidget, public InkingPointerHandler {
public:
    ModeChip(InkingWidget* parent, DemoMode target, const std::string& label, const InkingAnchorData& data)
        : InkingWidget(parent, data, Tag::Void), _target(target), _label(label) {}

    InkingLayoutItemMode GetLayoutItemMode() const noexcept override {
        return InkingLayoutItemMode::Auto;
    }

    bool HitTest(float worldX, float worldY) const override {
        return worldX >= GetAbsX() && worldX < GetAbsX() + GetWidth()
            && worldY >= GetAbsY() && worldY < GetAbsY() + GetHeight();
    }

    DemoMode Mode() const noexcept { return _target; }
    bool active = false;
    bool hovered = false;
    bool pressed = false;
    // 点击回调（场景指针管线派发到 onPointerClick 时触发）
    std::function<void(DemoMode)> onActivate;

protected:
    void onPointerHover(bool hover) override { hovered = hover; }
    void onPointerPress(InkingPointerButton button, bool press) override {
        if (button == InkingPointerButton::Primary) {
            pressed = press;
        }
    }
    void onPointerClick(InkingPointerButton button, float, float) override {
        if (button == InkingPointerButton::Primary && onActivate) {
            onActivate(_target);
        }
    }

public:
    void SubmitToRenderer(SDL_Renderer* r, float absX, float absY) const override {
        if (r == nullptr) {
            return;
        }
        std::uint8_t cr = 70, cg = 85, cb = 104;
        if (active) {
            cr = 32; cg = 110; cb = 190;
        }
        if (hovered && !pressed) {
            cr = 65; cg = 145; cb = 220;
        }
        if (pressed) {
            cr = 0; cg = 200; cb = 110;
        }
        DrawCard(r, absX, absY, static_cast<float>(GetWidth()), static_cast<float>(GetHeight()),
                 cr, cg, cb, active || pressed || hovered, _label, "", 2);
    }

private:
    DemoMode _target;
    std::string _label;
};

// ---------- 主角：prefab InkingButton 的派生壳 ----------
// InkingButton 自身只有状态入口和默认主题三态色；换图/改文字色这类外观由派生类在
// 三个状态钩子里自己写：进入改，离开（onStateNormal）改回。无需每帧同步。
class DemoButton : public InkingButton {
public:
    using InkingButton::InkingButton;

    int clicks = 0;

protected:
    void onStateNormal() override {
        SetAssetId(kBtnAtlasNormal);
        SetTextColor(0xFFFFFFFFu);
    }
    void onStateHover() override {
        SetAssetId(kBtnAtlasHover);
        SetTextColor(0xFFFFE08Au);
    }
    void onStatePressed() override {
        SetAssetId(kBtnAtlasPressed);
        SetTextColor(0xFFFFFFFFu);
    }
};

class HudBar : public InkingWidget {
public:
    HudBar(InkingWidget* parent, const InkingAnchorData& data)
        : InkingWidget(parent, data, Tag::Void) {}
    std::string modeText = "H STRICT 1 ROW";
    std::string lastText = "CLICK MODE ABOVE";

    void SubmitToRenderer(SDL_Renderer* r, float absX, float absY) const override {
        const float w = static_cast<float>(GetWidth());
        const float h = static_cast<float>(GetHeight());
        DrawRectPx(r, absX, absY, w, h, 24, 31, 40);
        DrawRectPx(r, absX, absY + h - 2.0f, w, 2.0f, 82, 140, 220);
        DrawText(r, "MODE:", absX + 42.0f, absY + 14.0f, 2, 150, 205, 255);
        DrawText(r, modeText, absX + 220.0f, absY + 14.0f, 2, 150, 205, 255);
        DrawText(r, lastText, absX + w * 0.76f, absY + 14.0f, 2, 255, 225, 130);
    }
};

// 持有 InkingLayout 的普通容器（继承 InkingWidget，不是 InkingComponent）。
class LayoutContainer : public InkingWidget {
public:
    LayoutContainer(InkingWidget* parent, const InkingAnchorData& data, const InkingLayoutSpec& spec)
        : InkingWidget(parent, data, Tag::Void), _layout(*this, spec) {}
    InkingLayout& Layout() noexcept { return _layout; }

private:
    InkingLayout _layout;
};

class DemoScene : public InkingScene {
public:
    explicit DemoScene(const InkingAnchorData& data) : InkingScene(nullptr, data) {}
    const std::string& GetSceneName() const noexcept override {
        static const std::string name = "ButtonDemoScene";
        return name;
    }
    void RenderTo(SDL_Renderer* r) { Render(r); }
};

InkingLayoutSpec SpecForMode(DemoMode mode) {
    InkingLayoutSpec s;
    s.horizontalGap = 14.0f;
    s.verticalGap = 12.0f;
    switch (mode) {
        case DemoMode::HStrict:
            s.mode = InkingLayoutMode::Horizontal;
            s.fillMode = InkingLayoutFillMode::Strict;
            break;
        case DemoMode::HAuto:
            s.mode = InkingLayoutMode::Horizontal;
            s.fillMode = InkingLayoutFillMode::Auto;
            s.horizontalCount = 3;
            break;
        case DemoMode::Grid4x2:
            s.mode = InkingLayoutMode::Grid;
            s.horizontalCount = 4;
            s.verticalCount = 2;
            break;
        case DemoMode::Grid3x2:
            s.mode = InkingLayoutMode::Grid;
            s.horizontalCount = 3;
            s.verticalCount = 2;
            break;
        case DemoMode::VStrict:
            s.mode = InkingLayoutMode::Vertical;
            s.fillMode = InkingLayoutFillMode::Strict;
            break;
    }
    return s;
}

const char* ModeShortText(DemoMode m) {
    switch (m) {
        case DemoMode::HStrict: return "H STRICT 1 ROW";
        case DemoMode::HAuto: return "H AUTO 3 PER ROW";
        case DemoMode::Grid4x2: return "GRID 4 X 2";
        case DemoMode::Grid3x2: return "GRID 3 X 2 CLIP";
        case DemoMode::VStrict: return "V STRICT 1 COL";
    }
    return "";
}

// 演示按钮的数据：底图 = 三态图集常态帧，Contain 适配（160x60 恰好 8:3 满铺）；
// 画不出图时退回占位色填充。三态切换在 DemoButton 的钩子里自己做。
InkingButtonData MakeDemoButtonData(int x, int y, const std::string& label) {
    InkingButtonData d;
    d.offsetX = static_cast<float>(x);
    d.offsetY = static_cast<float>(y);
    d.width = 160;
    d.height = 60;
    d.color = 0xFF2F3B4Au;
    d.assetId = kBtnAtlasNormal;
    d.fit = InkingImageFit::Contain;
    d.layoutItemMode = InkingLayoutItemMode::Auto;
    d.text = label;
    d.fontSize = 18.0f;
    d.textColor = 0xFFFFFFFFu;
    d.shape = InkingShapeSpec::RoundedRect(12.0f);
    return d;
}

struct DemoWorld {
    DemoScene scene;
    HudBar hud;
    LayoutContainer modeBar;
    std::array<std::unique_ptr<ModeChip>, kModeCount> chips;
    LayoutContainer board;
    std::vector<std::unique_ptr<DemoButton>> buttons;
    DemoMode mode = DemoMode::HStrict;

    DemoWorld(int width, int height)
        : scene(RectData(width, height)),
          hud(&scene, RectData(width, 52)),
          modeBar(&scene, RectData(width - 32, 38),
                  InkingLayoutSpec{0, 0, InkingLayoutMode::Horizontal, InkingLayoutFillMode::Strict, 8.0f, 8.0f}),
          board(&scene, RectData(width - 32, height - 152),
                InkingLayoutSpec{0, 0, InkingLayoutMode::Horizontal, InkingLayoutFillMode::Strict, 14.0f, 12.0f}) {
        RegisterDemoAssets();
        hud.ChangeZIndex(50);
        hud.ChangeOffset(0.0f, 0.0f);
        modeBar.ChangeOffset(16.0f, 60.0f);
        board.ChangeOffset(16.0f, 112.0f);

        const char* labels[kModeCount] = {"1 H-1ROW", "2 H-AUTO", "3 G-4X2", "4 G-3X2", "5 V-COL"};
        for (int i = 0; i < kModeCount; ++i) {
            const DemoMode m = static_cast<DemoMode>(i);
            chips[static_cast<std::size_t>(i)] =
                std::make_unique<ModeChip>(&modeBar, m, labels[i], RectData(120, 38));
            chips[static_cast<std::size_t>(i)]->onActivate = [this](DemoMode m) {
                ApplyMode(m);
                hud.lastText = "SWITCHED!";
            };
        }
        for (int i = 0; i < 8; ++i) {
            const int index = i;
            buttons.push_back(std::make_unique<DemoButton>(
                &board, MakeDemoButtonData(0, 0, "BTN " + std::to_string(i + 1))));
            // 点击走 InkingButton 的 clickedEvent：计数 + 文字更新（测运行期 SetText）
            buttons.back()->SetClicked([this, index]() {
                DemoButton* b = buttons[static_cast<std::size_t>(index)].get();
                ++b->clicks;
                b->SetText("HIT " + std::to_string(b->clicks));
                hud.lastText = "BTN " + std::to_string(index + 1)
                    + " HIT " + std::to_string(b->clicks);
            });
        }
        ApplyMode(mode);
    }

    void ApplyMode(DemoMode m) {
        mode = m;
        board.Layout().SetSpec(SpecForMode(m));
        hud.modeText = ModeShortText(m);
        for (auto& c : chips) {
            c->active = (c->Mode() == m);
        }
        scene.FlushLayouts();
    }

    void Resize(int w, int h) {
        scene.Resize(w, h);
        hud.Resize(w, 52);
        modeBar.Resize(w > 32 ? w - 32 : 0, 38);
        board.Resize(w > 32 ? w - 32 : 0, h > 124 ? h - 124 : 0);
    }

    InkingWidget* NodeAt(float x, float y) {
        InkingHitResult r = scene.QueryHit(x, y);
        return r.kind == InkingHitKind::Block ? r.target : nullptr;
    }

    void ResetClicks() {
        for (std::size_t i = 0; i < buttons.size(); ++i) {
            buttons[i]->clicks = 0;
            buttons[i]->SetText("BTN " + std::to_string(i + 1));
        }
        hud.lastText = "COUNT RESET";
    }

    void Render(SDL_Renderer* r) {
        scene.RenderTo(r);
    }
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

bool NearColor(const Px& p, int r, int g, int b, int tol = 36) {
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
    SDL_Surface* Shot(DemoScene& scene) {
        SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255);
        SDL_RenderClear(renderer);
        scene.RenderTo(renderer);
        return SDL_RenderReadPixels(renderer, nullptr);
    }
};

// 图集 + 三态钩子 + 文字 + 滞回快照的独立小场景验证（160x60 恰好等于图集帧的 8:3，Contain 满铺）
void TestAtlasButton() {
    constexpr int W = 240;
    constexpr int H = 140;
    Frame frame(W, H);
    DemoScene scene(RectData(W, H));
    scene.SetActiveFromLibrary(true);
    scene.FlushLayouts();

    InkingButtonData data = MakeDemoButtonData(40, 40, "ATLAS");
    DemoButton button(&scene, data);
    // Part B 没有 DemoWorld 统一订阅，这里自己接：点击 → 计数 + SetText
    button.SetClicked([&button]() {
        ++button.clicks;
        button.SetText("HIT " + std::to_string(button.clicks));
    });
    scene.BuildDrawList();

    // 常态：图集帧 0 深蓝 (52,101,164)；帧外是黑背景
    SDL_Surface* shot = frame.Shot(scene);
    CHECK(shot != nullptr);
    CHECK(NearColor(ReadPx(shot, 55, 70), 52, 101, 164));
    CHECK(NearColor(ReadPx(shot, 10, 10), 0, 0, 0));
    // 圆角外透明 → 露出黑背景
    CHECK(NearColor(ReadPx(shot, 41, 41), 0, 0, 0, 60));
    SDL_DestroySurface(shot);

    // 悬停：状态变，onStateHover 钩子自动切到帧 1 亮蓝 (76,155,232)
    CHECK(button.SetHovered(true));
    CHECK(button.GetState() == InkingThreeState::Hover);
    CHECK(button.GetAssetId() == kBtnAtlasHover);
    shot = frame.Shot(scene);
    CHECK(NearColor(ReadPx(shot, 55, 70), 76, 155, 232));
    SDL_DestroySurface(shot);

    // 按下：onStatePressed 自动切到帧 2 绿 (28,150,84)
    CHECK(button.SetPressed(true));
    CHECK(button.GetAssetId() == kBtnAtlasPressed);
    shot = frame.Shot(scene);
    CHECK(NearColor(ReadPx(shot, 55, 70), 28, 150, 84));
    SDL_DestroySurface(shot);

    // 松开回悬停，再移出回常态：子图回到帧 0
    CHECK(button.SetPressed(false));
    CHECK(button.GetAssetId() == kBtnAtlasHover);
    CHECK(button.SetHovered(false));
    CHECK(button.GetAssetId() == kBtnAtlasNormal);
    shot = frame.Shot(scene);
    CHECK(NearColor(ReadPx(shot, 55, 70), 52, 101, 164));
    SDL_DestroySurface(shot);

    // 走场景指针管线点击一次：clicks +1，文字经 SetText 变为 HIT 1
    scene.SetPointerState(120.0f, 70.0f, false, true);
    scene.DispatchPointer();
    scene.SetPointerState(120.0f, 70.0f, true, true);
    scene.DispatchPointer();
    scene.SetPointerState(120.0f, 70.0f, false, true);
    scene.DispatchPointer();
    CHECK(button.clicks == 1);
    CHECK(button.GetText() == "HIT 1");

    // 滞回快照：常态按当前几何；进入悬停时拍下当时几何，悬停中改小尺寸仍按快照判命中，
    // 移出快照几何才离开；回常态清空快照，命中回到当前几何
    scene.SetPointerState(5.0f, 5.0f, false, true);  // 指针先移出按钮回常态
    scene.DispatchPointer();
    CHECK(button.GetState() == InkingThreeState::Normal);
    CHECK(button.HitTest(41.0f, 70.0f));   // 常态内缘
    CHECK(!button.HitTest(38.0f, 70.0f));  // 常态左缘外 2px miss
    // 指针真正进入（走场景管线，进入悬停时拍下 160x60 几何）
    scene.SetPointerState(120.0f, 70.0f, false, true);
    scene.DispatchPointer();
    CHECK(button.GetState() == InkingThreeState::Hover);
    CHECK(button.GetAssetId() == kBtnAtlasHover);
    CHECK(!button.HitTest(38.0f, 70.0f));  // 悬停快照 = 进入时常态几何，不会外扩出隐形环
    CHECK(button.Resize(80, 30));          // 悬停中改小（按钮自身当前几何 80x30）
    CHECK(button.HitTest(180.0f, 70.0f));  // 快照仍是 160x60：原右侧仍算命中
    CHECK(button.HitTest(180.0f, 90.0f));  // 原下侧仍算命中
    scene.SetPointerState(205.0f, 70.0f, false, true);  // 移出快照右缘才离开
    scene.DispatchPointer();
    CHECK(button.GetState() == InkingThreeState::Normal);
    CHECK(button.GetAssetId() == kBtnAtlasNormal);
    CHECK(!button.HitTest(180.0f, 70.0f)); // 回常态清快照，按当前 80x30 判定 miss
    CHECK(button.HitTest(41.0f, 50.0f));
    CHECK(button.Resize(160, 60));

    // 换回未注册编号应被拒绝并保留旧图（换图入口的边界行为）
    CHECK(!button.SetAssetId(999));
    CHECK(button.GetAssetId() == kBtnAtlasNormal);
}

int RunSelfTest() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    RegisterDemoAssets();

    // ---- Part A：布局 + 场景指针管线 + InkingButton 点击 ----
    DemoWorld world(760, 560);
    world.scene.SetActiveFromLibrary(true);
    world.scene.FlushLayouts();

    auto hover = [&](float x, float y) {
        world.scene.SetPointerState(x, y, false, true);
        world.scene.DispatchPointer();
    };
    auto press = [&](float x, float y) {
        world.scene.SetPointerState(x, y, true, true);
        world.scene.DispatchPointer();
    };
    auto release = [&](float x, float y) {
        world.scene.SetPointerState(x, y, false, true);
        world.scene.DispatchPointer();
    };
    auto clickAt = [&](float x, float y) {
        hover(x, y);
        press(x, y);
        release(x, y);
    };

    // 1. 初始严格横向：8 个全在同一行
    for (int i = 1; i < 8; ++i) {
        CHECK(std::fabs(world.buttons[static_cast<std::size_t>(i)]->GetAbsY()
                        - world.buttons[0]->GetAbsY()) < 0.05f);
    }

    // 2. 指针管线点击第 2 个排列按钮（横自 3/排）-> 第 4 个按钮必须掉到第 2 行
    const ModeChip* chip1 = world.chips[1].get();
    clickAt(chip1->GetAbsX() + 10.0f, chip1->GetAbsY() + 10.0f);
    CHECK(world.mode == DemoMode::HAuto);
    CHECK(world.chips[1]->active && !world.chips[0]->active);
    CHECK(world.buttons[3]->GetAbsY() > world.buttons[0]->GetAbsY() + 20.0f);

    // 3. 点击第 3 个排列按钮（Grid 4x2）-> B 列优先：b1 应在 b0 正下方且同 x
    const ModeChip* chip2 = world.chips[2].get();
    clickAt(chip2->GetAbsX() + 10.0f, chip2->GetAbsY() + 10.0f);
    CHECK(world.mode == DemoMode::Grid4x2);
    CHECK(world.buttons[1]->GetAbsY() > world.buttons[0]->GetAbsY() + 50.0f
          && std::fabs(world.buttons[1]->GetX() - world.buttons[0]->GetX()) < 0.1f);

    // 4. 点击第 5 个排列按钮（纵向严格）-> 所有按钮 x 相同、y 递增
    const ModeChip* chip4 = world.chips[4].get();
    clickAt(chip4->GetAbsX() + 10.0f, chip4->GetAbsY() + 10.0f);
    CHECK(world.mode == DemoMode::VStrict);
    CHECK(world.buttons[1]->GetAbsY() > world.buttons[0]->GetAbsY()
          && std::fabs(world.buttons[1]->GetX() - world.buttons[0]->GetX()) < 0.1f);

    // 5. 点普通按钮：点击管线走通，计数与文字联动，且不改变排列模式
    DemoButton* b0 = world.buttons[0].get();
    clickAt(b0->GetAbsX() + b0->GetWidth() * 0.5f, b0->GetAbsY() + b0->GetHeight() * 0.5f);
    clickAt(b0->GetAbsX() + b0->GetWidth() * 0.5f, b0->GetAbsY() + b0->GetHeight() * 0.5f);
    CHECK(b0->clicks == 2);
    CHECK(b0->GetText() == "HIT 2");
    CHECK(world.mode == DemoMode::VStrict);
    CHECK(world.hud.lastText == "BTN 1 HIT 2");

    // 6. 悬停/按下：三态状态与图集子图联动（由 DemoButton 的状态钩子自动切换）
    hover(b0->GetAbsX() + b0->GetWidth() * 0.5f, b0->GetAbsY() + b0->GetHeight() * 0.5f);
    CHECK(b0->GetState() == InkingThreeState::Hover);
    CHECK(b0->GetAssetId() == kBtnAtlasHover);
    press(b0->GetAbsX() + b0->GetWidth() * 0.5f, b0->GetAbsY() + b0->GetHeight() * 0.5f);
    CHECK(b0->GetState() == InkingThreeState::Pressed);
    CHECK(b0->GetAssetId() == kBtnAtlasPressed);
    // 松开在原点：回悬停态，且构成一次完整点击（计数 +1、文字更新）
    release(b0->GetAbsX() + b0->GetWidth() * 0.5f, b0->GetAbsY() + b0->GetHeight() * 0.5f);
    CHECK(b0->GetState() == InkingThreeState::Hover);
    CHECK(b0->GetAssetId() == kBtnAtlasHover);
    CHECK(b0->clicks == 3);
    CHECK(b0->GetText() == "HIT 3");

    // 7. Grid 3x2：第 7 个按钮溢出到裁剪区外，QueryHit 打不到
    const ModeChip* chip3 = world.chips[3].get();
    clickAt(chip3->GetAbsX() + 10.0f, chip3->GetAbsY() + 10.0f);
    CHECK(world.mode == DemoMode::Grid3x2);
    DemoButton* ov = world.buttons[6].get();
    CHECK(world.NodeAt(ov->GetAbsX() + 5.0f, ov->GetAbsY() + 5.0f) == nullptr);

    // ---- Part B：独立小场景验图集像素与三态子图 ----
    TestAtlasButton();

    SDL_Quit();
    if (g_failures == 0) {
        std::printf("self-test OK: layout modes + pointer pipeline + InkingButton click/text"
                    " + atlas three-state sub-image + atlas pixels all pass\n");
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

    // 本机 Wayland 原生 + 软件渲染器实测点击变色/文字重绘均正常，保持此配置。
    SDL_Window* window = SDL_CreateWindow("InkingButton Demo - Click Mode Buttons", 760, 560,
                                          SDL_WINDOW_RESIZABLE);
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
    std::printf("window shown, driver=%s, renderer=%s (click top 5 mode buttons, or keys 1-5 / F1-F5)\n",
                SDL_GetCurrentVideoDriver(), SDL_GetRendererName(renderer));
    std::fflush(stdout);

    {
        DemoWorld world(760, 560);
        world.scene.FlushLayouts();
        world.scene.SetActiveFromLibrary(true);

        bool running = true;
        bool pointerInside = true;
        float lastMs = static_cast<float>(SDL_GetTicks());
        while (running) {
            const float nowMs = static_cast<float>(SDL_GetTicks());
            const float deltaSeconds = (nowMs - lastMs) / 1000.0f;
            lastMs = nowMs;

            int winW = 760;
            int winH = 560;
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
                    } else if (k == SDLK_1 || k == SDLK_KP_1 || k == SDLK_F1) {
                        world.ApplyMode(DemoMode::HStrict);
                    } else if (k == SDLK_2 || k == SDLK_KP_2 || k == SDLK_F2) {
                        world.ApplyMode(DemoMode::HAuto);
                    } else if (k == SDLK_3 || k == SDLK_KP_3 || k == SDLK_F3) {
                        world.ApplyMode(DemoMode::Grid4x2);
                    } else if (k == SDLK_4 || k == SDLK_KP_4 || k == SDLK_F4) {
                        world.ApplyMode(DemoMode::Grid3x2);
                    } else if (k == SDLK_5 || k == SDLK_KP_5 || k == SDLK_F5) {
                        world.ApplyMode(DemoMode::VStrict);
                    } else if (k == SDLK_R) {
                        world.ResetClicks();
                    }
                }
            }

            // 指针管线：轮询鼠标 → 场景派发（hover/press/click 由 InkingButton/ModeChip 自己接）
            float mx = 0.0f;
            float my = 0.0f;
            const SDL_MouseButtonFlags mask = SDL_GetMouseState(&mx, &my);
            world.scene.SetPointerState(mx * scaleX, my * scaleY,
                                        (mask & SDL_BUTTON_LMASK) != 0u, pointerInside);
            world.scene.DispatchPointer();

            // 三态外观由 DemoButton 的状态钩子自己切图/换字色（不需要每帧同步）
            world.scene.TickFrame(deltaSeconds);

            SDL_SetRenderDrawColor(renderer, 236, 240, 246, 255);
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
