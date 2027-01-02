/*
 * InkingButton 派生类 + 点击复制 + InkingLayout 自动排布演示（独立示例，不进库构建）。
 *
 * 编译示例（Linux，仓库根目录）：
 *   g++ -std=c++20 -Iinclude \
 *     -isystem <SDL3 include-revision> -isystem <SDL3 include-config> \
 *     examples/InkingButtonAddDemo.cpp -Lbuild/linux-debug/bin -l inking \
 *     -L<libSDL3 目录> -lSDL3 -o build/linux-debug/bin/inking_button_add_demo
 *
 * 玩法：按钮是派生类 AddButton（继承 InkingButton），外观不走 data 的固定色，而是在
 * onStateNormal / onStateHover / onStatePressed 三个状态钩子里自己改：常态把
 * color/textColor 写回 0（跟随 InkingConfig 主题三态色），悬停/按下改成自定义蓝底配色。
 * 点击任意按钮 → 用它的原始配置新建一个相同的 AddButton 挂到同一个 InkingLayout 容器下；
 * 容器按宽度自动换行排列（每排 4 个，超出换下一排）。新按钮同样可点，继续复制。
 *
 * 无头自测：加参数 --self-test。
 */

#include <SDL3/SDL.h>

#include <dataStruct/InkingAnchorData.h>
#include <layout/InkingLayout.h>
#include <prefab/InkingButton.h>
#include <scene/InkingScene.h>
#include <text/InkingText.h>
#include <widget/InkingWidget.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

namespace {

// 派生按钮：外观在状态钩子里自己管。
// 常态写回 0 -> 跟随 InkingConfig 主题三态色；悬停/按下自定义蓝底配色。
class AddButton : public InkingButton {
public:
    AddButton(InkingWidget* parent, const InkingButtonData& data)
        : InkingButton(parent, data), _baseData(data) {}

    // 克隆用的原始配置：不取 GetData()（钩子里的 SetColor/SetTextColor 会改实时数据，
    // 悬停时取会把悬停色固化成新按钮的底色），而是构造时留下的那份配置。
    InkingButtonData CloneData() const noexcept { return _baseData; }

protected:
    void onStateNormal() override {
        SetColor(0);       // 0 = 跟随主题默认底色（SurfaceLow / SurfaceHigh / Accent）
        SetTextColor(0);   // 0 = 跟随主题默认文字色（TextPrimary / TextOnAccent）
    }
    void onStateHover() override {
        SetColor(0xFF4A90E2u);
        SetTextColor(0xFFFFFFFFu);
    }
    void onStatePressed() override {
        SetColor(0xFF2E6DB4u);
        SetTextColor(0xFFFFE08Au);
    }

private:
    InkingButtonData _baseData;
};

InkingAnchorData RectData(int w, int h) {
    InkingAnchorData d;
    d.width = w;
    d.height = h;
    return d;
}

// 持有 InkingLayout 的普通容器（子节点挂到它下面就会被它排布）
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
        static const std::string name = "ButtonAddDemoScene";
        return name;
    }
    void RenderTo(SDL_Renderer* r) { Render(r); }
};

InkingTextData MakeHintData() {
    InkingTextData d;
    d.width = 712;
    d.height = 28;
    d.text = "Click a button to add an identical one.";
    d.fontSize = 16.0f;
    d.alignH = InkingTextAlignH::Left;
    d.alignV = InkingTextAlignV::Middle;
    return d;
}

InkingLayoutSpec MakeBoardSpec() {
    InkingLayoutSpec s;
    s.mode = InkingLayoutMode::Horizontal;
    s.fillMode = InkingLayoutFillMode::Auto;
    s.horizontalGap = 14.0f;
    s.verticalGap = 14.0f;
    s.horizontalCount = 0;  // 0 = 按容器宽度自动换行
    return s;
}

// 按钮的初始数据：不设置 color / textColor（保持 0），按状态的外观由 AddButton 的钩子决定
InkingButtonData MakeButtonData() {
    InkingButtonData d;
    d.width = 160;
    d.height = 60;
    d.text = "ADD";
    d.fontSize = 20.0f;
    d.shape = InkingShapeSpec::RoundedRect(12.0f);
    d.layoutItemMode = InkingLayoutItemMode::Unchanged;  // 保持自然尺寸 160x60，不拉伸
    return d;
}

struct DemoWorld {
    DemoScene scene;
    InkingText hint;
    LayoutContainer board;
    std::vector<std::unique_ptr<AddButton>> buttons;

    DemoWorld()
        : scene(RectData(760, 560)),
          hint(&scene, MakeHintData()),
          board(&scene, RectData(712, 480), MakeBoardSpec()) {
        hint.ChangeOffset(24.0f, 18.0f);
        board.ChangeOffset(24.0f, 60.0f);
        SpawnFrom(MakeButtonData());  // 首个按钮：派生类 AddButton
    }

    // 用给定数据构造一个 AddButton，挂到布局容器下，并绑定"点击后复制自己"
    AddButton* SpawnFrom(const InkingButtonData& data) {
        auto button = std::make_unique<AddButton>(&board, data);
        AddButton* raw = button.get();
        raw->SetClicked([this, raw]() { SpawnFrom(raw->CloneData()); });
        buttons.push_back(std::move(button));
        scene.FlushLayouts();
        hint.SetText("Click a button to add an identical one. Buttons: "
                     + std::to_string(buttons.size()));
        return raw;
    }
};

// ---------- 无头自测 ----------
int g_failures = 0;

void Check(bool ok, const char* what, int line) {
    if (!ok) {
        std::fprintf(stderr, "self-test fail line %d: %s\n", line, what);
        ++g_failures;
    }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

bool Near(float a, float b) { return std::fabs(a - b) < 0.05f; }

bool SameShape(const InkingShapeSpec& a, const InkingShapeSpec& b) {
    return a.kind == b.kind && a.radius == b.radius;
}

bool SameData(const InkingButtonData& a, const InkingButtonData& b) {
    return a.width == b.width && a.height == b.height
        && Near(a.offsetX, b.offsetX) && Near(a.offsetY, b.offsetY)
        && a.text == b.text && a.fontSize == b.fontSize
        && a.fontAssetId == b.fontAssetId && a.textColor == b.textColor
        && a.color == b.color && a.assetId == b.assetId && a.fit == b.fit
        && a.layoutItemMode == b.layoutItemMode && SameShape(a.shape, b.shape);
}

void HoverAt(DemoScene& scene, float x, float y) {
    scene.SetPointerState(x, y, false, true);
    scene.DispatchPointer();
}

void ClickAt(DemoScene& scene, float x, float y) {
    scene.SetPointerState(x, y, false, true);
    scene.DispatchPointer();
    scene.SetPointerState(x, y, true, true);
    scene.DispatchPointer();
    scene.SetPointerState(x, y, false, true);
    scene.DispatchPointer();
}

int RunSelfTest() {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    DemoWorld world;
    world.scene.SetActiveFromLibrary(true);
    world.scene.FlushLayouts();

    // 初始：一个派生自 InkingButton 的 AddButton，数据里 color/textColor 保持 0
    CHECK(world.buttons.size() == 1);
    CHECK(world.buttons[0]->GetData().color == 0);
    CHECK(world.buttons[0]->GetData().textColor == 0);
    CHECK(world.buttons[0]->GetState() == InkingThreeState::Normal);
    CHECK(world.hint.GetText().find("Buttons: 1") != std::string::npos);

    const InkingButtonData original = world.buttons[0]->CloneData();
    const float firstX = world.buttons[0]->GetAbsX();
    const float firstY = world.buttons[0]->GetAbsY();

    // 状态钩子生效：悬停改成自定义蓝底白字，移出 onStateNormal 写回 0 恢复主题默认
    HoverAt(world.scene, firstX + 80.0f, firstY + 30.0f);
    CHECK(world.buttons[0]->GetState() == InkingThreeState::Hover);
    CHECK(world.buttons[0]->GetData().color == 0xFF4A90E2u);
    CHECK(world.buttons[0]->GetData().textColor == 0xFFFFFFFFu);
    HoverAt(world.scene, 5.0f, 5.0f);
    CHECK(world.buttons[0]->GetState() == InkingThreeState::Normal);
    CHECK(world.buttons[0]->GetData().color == 0);
    CHECK(world.buttons[0]->GetData().textColor == 0);

    // 点击第一个按钮 → 生成一个相同配置的 AddButton 实例
    ClickAt(world.scene, firstX + 80.0f, firstY + 30.0f);
    CHECK(world.buttons.size() == 2);
    CHECK(world.buttons[1].get() != world.buttons[0].get());
    CHECK(SameData(world.buttons[0]->CloneData(), original));
    // 克隆以原始配置构造，不带悬停态的临时色（color/textColor 仍为 0）
    CHECK(SameData(world.buttons[1]->CloneData(), original));
    CHECK(world.buttons[1]->GetData().color == 0);
    CHECK(world.buttons[1]->GetData().textColor == 0);
    CHECK(world.hint.GetText().find("Buttons: 2") != std::string::npos);

    // 布局排列：同排，x 相差 160+14，y 相同
    CHECK(Near(world.buttons[1]->GetAbsX(), firstX + 174.0f));
    CHECK(Near(world.buttons[1]->GetAbsY(), firstY));
    CHECK(world.buttons[1]->GetWidth() == 160 && world.buttons[1]->GetHeight() == 60);

    // 克隆出来的按钮同样带派生类钩子：悬停会变自定义蓝
    HoverAt(world.scene,
            world.buttons[1]->GetAbsX() + 80.0f,
            world.buttons[1]->GetAbsY() + 30.0f);
    CHECK(world.buttons[1]->GetState() == InkingThreeState::Hover);
    CHECK(world.buttons[1]->GetData().color == 0xFF4A90E2u);

    // 点击这个克隆按钮也能继续复制（第 3 个）
    ClickAt(world.scene,
            world.buttons[1]->GetAbsX() + 80.0f,
            world.buttons[1]->GetAbsY() + 30.0f);
    CHECK(world.buttons.size() == 3);
    CHECK(SameData(world.buttons[2]->CloneData(), original));
    CHECK(Near(world.buttons[2]->GetAbsX(), firstX + 348.0f));
    CHECK(Near(world.buttons[2]->GetAbsY(), firstY));

    // 第 4 个仍在第一排（宽度 712：4*160 + 3*14 = 682 装得下）
    ClickAt(world.scene,
            world.buttons[2]->GetAbsX() + 80.0f,
            world.buttons[2]->GetAbsY() + 30.0f);
    CHECK(world.buttons.size() == 4);
    CHECK(Near(world.buttons[3]->GetAbsX(), firstX + 522.0f));
    CHECK(Near(world.buttons[3]->GetAbsY(), firstY));

    // 第 5 个自动换到第二排：x 回到首列，y 下移 60+14
    ClickAt(world.scene,
            world.buttons[3]->GetAbsX() + 80.0f,
            world.buttons[3]->GetAbsY() + 30.0f);
    CHECK(world.buttons.size() == 5);
    CHECK(SameData(world.buttons[4]->CloneData(), original));
    CHECK(Near(world.buttons[4]->GetAbsX(), firstX));
    CHECK(Near(world.buttons[4]->GetAbsY(), firstY + 74.0f));
    CHECK(world.hint.GetText().find("Buttons: 5") != std::string::npos);

    // 新按钮确实在第二排可命中（布局 + 命中索引一致）
    InkingWidget* hit = world.buttons[4].get();
    const InkingHitResult result = world.scene.QueryHit(
        world.buttons[4]->GetAbsX() + 80.0f, world.buttons[4]->GetAbsY() + 30.0f);
    CHECK(result.kind == InkingHitKind::Block && result.target == hit);

    // 点在空白处不会生成新按钮
    ClickAt(world.scene, 5.0f, 5.0f);
    CHECK(world.buttons.size() == 5);

    SDL_Quit();
    if (g_failures == 0) {
        std::printf("self-test OK: inherited AddButton + state hooks + click clone + layout wrap\n");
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

    SDL_Window* window = SDL_CreateWindow("InkingButton Inherit Demo - click to clone",
                                          760, 560, SDL_WINDOW_RESIZABLE);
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
    std::printf("window shown, driver=%s, renderer=%s (click buttons to clone)\n",
                SDL_GetCurrentVideoDriver(), SDL_GetRendererName(renderer));
    std::fflush(stdout);

    {
        DemoWorld world;
        world.scene.FlushLayouts();
        world.scene.SetActiveFromLibrary(true);

        bool running = true;
        bool pointerInside = true;
        while (running) {
            int winW = 760;
            int winH = 560;
            SDL_GetWindowSize(window, &winW, &winH);
            int outW = winW;
            int outH = winH;
            SDL_GetRenderOutputSize(renderer, &outW, &outH);
            const float scaleX = winW > 0 ? static_cast<float>(outW) / static_cast<float>(winW) : 1.0f;
            const float scaleY = winH > 0 ? static_cast<float>(outH) / static_cast<float>(winH) : 1.0f;
            world.scene.Resize(outW, outH);
            world.board.Resize(outW > 48 ? outW - 48 : 0, outH > 100 ? outH - 80 : 0);

            SDL_Event ev{};
            while (SDL_PollEvent(&ev)) {
                if (ev.type == SDL_EVENT_QUIT) {
                    running = false;
                } else if (ev.type == SDL_EVENT_WINDOW_MOUSE_ENTER) {
                    pointerInside = true;
                } else if (ev.type == SDL_EVENT_WINDOW_MOUSE_LEAVE) {
                    pointerInside = false;
                } else if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat
                           && ev.key.key == SDLK_ESCAPE) {
                    running = false;
                }
            }

            float mx = 0.0f;
            float my = 0.0f;
            const SDL_MouseButtonFlags mask = SDL_GetMouseState(&mx, &my);
            world.scene.SetPointerState(mx * scaleX, my * scaleY,
                                        (mask & SDL_BUTTON_LMASK) != 0u, pointerInside);
            world.scene.DispatchPointer();

            SDL_SetRenderDrawColor(renderer, 236, 240, 246, 255);
            SDL_RenderClear(renderer);
            world.scene.RenderTo(renderer);
            SDL_RenderPresent(renderer);
            SDL_Delay(16);
        }
        world.scene.SetActiveFromLibrary(false);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
