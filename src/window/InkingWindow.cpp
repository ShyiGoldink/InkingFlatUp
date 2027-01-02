#include <window/InkingWindow.h>

#include <timeline/Timeline.h>
#include <scene/InkingScene.h>
#include <scene/InkingSceneLibrary.h>
#include <render/InkingTextTexture.h>
#include <timeline/Timeline.h>
#include <input/ShortcutRegistry.h>
#include <audio/InkingAudio.h>
#include <render/InkingRendererCleanup.h>

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace {

constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr int kDwmcpRound = 2;
constexpr int kDwmcpDoNotRound = 1;

constexpr DWORD kDwmwaBorderColor = 34;
constexpr DWORD kDwmColorNone = 0xFFFFFFFEu;

using DwmSetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, LPCVOID, DWORD);
using DwmGetWindowAttributeFn = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);

struct DwmApi {
    DwmSetWindowAttributeFn setAttribute = nullptr;
    DwmGetWindowAttributeFn getAttribute = nullptr;

    DwmApi() {
        HMODULE module = ::LoadLibraryW(L"dwmapi.dll");
        if (module == nullptr) {
            return;
        }
        setAttribute = reinterpret_cast<DwmSetWindowAttributeFn>(
            reinterpret_cast<void*>(
                ::GetProcAddress(module, "DwmSetWindowAttribute")));
        getAttribute = reinterpret_cast<DwmGetWindowAttributeFn>(
            reinterpret_cast<void*>(
                ::GetProcAddress(module, "DwmGetWindowAttribute")));
    }
};

DwmApi& dwmApi() {
    static DwmApi api;
    return api;
}

HWND NativeWindowHandle(SDL_Window* window) {
    if (window == nullptr) {
        return nullptr;
    }
    return static_cast<HWND>(SDL_GetPointerProperty(
        SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER,
        nullptr));
}

bool RequestRoundedCorners(SDL_Window* window, bool rounded) {
    HWND hwnd = NativeWindowHandle(window);
    if (hwnd == nullptr || dwmApi().setAttribute == nullptr) {
        return false;
    }

    const int preference = rounded ? kDwmcpRound : kDwmcpDoNotRound;
    if (FAILED(dwmApi().setAttribute(hwnd, kDwmwaWindowCornerPreference,
                                     &preference, sizeof(preference)))) {
        return false;
    }

    if (dwmApi().getAttribute == nullptr) {
        return true;
    }
    int actual = 0;
    if (FAILED(dwmApi().getAttribute(hwnd, kDwmwaWindowCornerPreference, &actual,
                                     sizeof(actual)))) {
        return true;
    }
    return actual == preference;
}

bool RequestNoDwmFrame(SDL_Window* window) {
    HWND hwnd = NativeWindowHandle(window);
    if (hwnd == nullptr || dwmApi().setAttribute == nullptr) {
        return false;
    }

    bool ok = false;
    if (SUCCEEDED(dwmApi().setAttribute(hwnd, kDwmwaBorderColor, &kDwmColorNone,
                                        sizeof(kDwmColorNone)))) {
        ok = true;
    }
    const int square = kDwmcpDoNotRound;
    if (SUCCEEDED(dwmApi().setAttribute(hwnd, kDwmwaWindowCornerPreference,
                                        &square, sizeof(square)))) {
        ok = true;
    }
    return ok;
}

}

#else

namespace {

bool RequestRoundedCorners(SDL_Window*, bool) { return false; }

bool RequestNoDwmFrame(SDL_Window*) { return false; }

}

#endif

namespace {

void LogInfo(const std::string& message) {
    std::fprintf(stderr, "[InkingWindow] INFO %s\n", message.c_str());
}
void LogWarn(const std::string& message) {
    std::fprintf(stderr, "[InkingWindow] WARN %s\n", message.c_str());
}
void LogError(const std::string& message) {
    std::fprintf(stderr, "[InkingWindow] ERROR %s\n", message.c_str());
}

constexpr float kZoomCandidates[] = {0.25f, 0.4f, 0.5f, 0.67f, 0.75f, 1.0f,
                                     1.25f, 1.5f, 1.75f, 2.0f, 2.5f, 3.0f,
                                     4.0f};
constexpr std::chrono::microseconds kFrameInterval{16000};

constexpr std::chrono::milliseconds kAutoQuitAfter{2000};

std::chrono::milliseconds AutoQuitDuration() {
    const char* raw = SDL_getenv("INK_AUTOQUIT_MS");
    if (raw == nullptr || *raw == '\0') {
        return kAutoQuitAfter;
    }
    char* end = nullptr;
    const long value = std::strtol(raw, &end, 10);
    if (end == raw || value <= 0) {
        return kAutoQuitAfter;
    }
    return std::chrono::milliseconds{value};
}

InkingAnchorData rootAnchorData() {
    InkingAnchorData data;
    data.width = InkingConfig::GetDesignWidth();
    data.height = InkingConfig::GetDesignHeight();
    return data;
}

float letterboxMagnification(SDL_Window* window) {
    int pixelWidth = 0;
    int pixelHeight = 0;
    if (window == nullptr
        || !SDL_GetWindowSizeInPixels(window, &pixelWidth, &pixelHeight)
        || pixelWidth <= 0 || pixelHeight <= 0) {
        return 1.0f;
    }

    const float scaleX = static_cast<float>(pixelWidth)
                       / static_cast<float>(InkingConfig::GetDesignWidth());
    const float scaleY = static_cast<float>(pixelHeight)
                       / static_cast<float>(InkingConfig::GetDesignHeight());
    return scaleX < scaleY ? scaleX : scaleY;
}

struct WindowState {
    SDL_Window*   window = nullptr;
    SDL_Renderer* renderer = nullptr;
    bool          rendererReady = false;
    bool          vsyncActive = false;
    bool          open = false;
    std::string   sceneName;

    InkingTimeline timeline;
    std::chrono::steady_clock::time_point previousFrame{};
    std::chrono::steady_clock::time_point start{};
    bool pumpReady = false;

    struct FrameTask {
        int framesLeft = 0;
        std::function<void()> action;
    };
    std::vector<FrameTask> frameTasks;

    SDL_Cursor* cursors[InkingCursorShapeCount] = {};
    InkingCursorShape appliedCursor = InkingCursorShape::Default;

    bool cursorApplied = false;

    std::uint64_t cursorUpdates = 0;

    std::uint64_t droppedFiles = 0;
    std::vector<float> zoomCandidates;
};

WindowState& state() {
    static WindowState instance;
    return instance;
}

void toDesign(SDL_Renderer* renderer, float windowX, float windowY,
              float& designX, float& designY) {
    designX = windowX;
    designY = windowY;
    if (renderer != nullptr) {
        SDL_RenderCoordinatesFromWindow(renderer, windowX, windowY,
                                        &designX, &designY);
    }
}

bool pumpEvents(WindowState& s, InkingMouseInput& mouse, InkingKeyboardInput& keyboard,
                InkingWindow& window) {
    bool running = true;
    SDL_Event event{};

    {
        int windowWidth = 0;
        int windowHeight = 0;
        SDL_GetWindowSize(s.window, &windowWidth, &windowHeight);
        mouse.SetWindowSize(static_cast<float>(windowWidth),
                            static_cast<float>(windowHeight));
    }

    while (SDL_PollEvent(&event)) {
        switch (event.type) {
            case SDL_EVENT_QUIT:
                LogInfo("收到退出事件");
                running = false;
                break;

            case SDL_EVENT_KEY_DOWN:

                keyboard.UpdateFromSDL(event);
                if (event.key.key == SDLK_ESCAPE) {

                    if (window.IsFullscreen()) {
                        LogInfo("按下 ESC，退出全屏");
                        window.SetFullscreen(false);
                    } else {
                        LogInfo("按下 ESC，请求退出");
                        window.RequestClose();
                    }
                } else if (event.key.key == SDLK_F11) {

                    window.ToggleFullscreen();
                }
                break;

            case SDL_EVENT_KEY_UP:
                keyboard.UpdateFromSDL(event);
                break;

            case SDL_EVENT_TEXT_INPUT:

                keyboard.UpdateFromSDL(event);
                break;

            case SDL_EVENT_WINDOW_FOCUS_LOST:

                keyboard.ClearHeldKeys();
                break;

            case SDL_EVENT_WINDOW_ENTER_FULLSCREEN:
                window.SetFullscreen(true);
                break;

            case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                window.SetFullscreen(false);
                break;

            case SDL_EVENT_MOUSE_MOTION:
            case SDL_EVENT_MOUSE_WHEEL:
                mouse.UpdateFromSDL(event);
                break;

            case SDL_EVENT_DROP_FILE:
                if (event.drop.data != nullptr && event.drop.data[0] != '\0') {
                    ++s.droppedFiles;
                    LogInfo(std::string("拖入文件：") + event.drop.data);
                }
                break;

            case SDL_EVENT_FINGER_DOWN:
            case SDL_EVENT_FINGER_MOTION:
            case SDL_EVENT_FINGER_UP:
            case SDL_EVENT_FINGER_CANCELED:
                mouse.UpdateFromSDL(event);
                break;

            case SDL_EVENT_MOUSE_BUTTON_DOWN:
            case SDL_EVENT_MOUSE_BUTTON_UP:
                mouse.UpdateFromSDL(event);

                                break;

            default:
                break;
        }
    }

    const InkingMousePosition& windowPoint = mouse.GetState().position;
    float designX = 0.0f;
    float designY = 0.0f;
    toDesign(s.renderer, static_cast<float>(windowPoint.x),
             static_cast<float>(windowPoint.y), designX, designY);
    mouse.SetDesignPosition(designX, designY);

    return running;
}

void dispatchPointer(WindowState& s, const InkingMouseInput& mouse) {
    InkingScene* scene = InkingSceneLibrary::GetActiveScene();
    if (scene == nullptr) {
        return;
    }

    const InkingMouseState& state = mouse.GetState();

    const SDL_WindowFlags windowFlags =
        s.window != nullptr ? SDL_GetWindowFlags(s.window) : 0;
    const bool inside =
        s.window != nullptr
        && (((windowFlags & (SDL_WINDOW_MOUSE_FOCUS | SDL_WINDOW_INPUT_FOCUS)) != 0)
            || mouse.IsTouchActive());

    scene->SetPointerWheel(state.wheelX, state.wheelY);

    InkingPointerDownState down;
    down.primary = state.leftButtonDown;
    down.secondary = state.rightButtonDown;
    scene->SetPointerState(state.design.x, state.design.y, down, inside,
                           state.source);
    scene->DispatchPointer();
}

void dispatchKeyboard(const InkingKeyboardInput& keyboard) {
    InkingScene* scene = InkingSceneLibrary::GetActiveScene();
    if (scene == nullptr) {
        return;
    }

    scene->SetKeyboardInput(keyboard);
    scene->DispatchKeyboard();
}

void syncMagnification(WindowState& s, InkingWindow& window) {
    const float magnification = letterboxMagnification(s.window);
    const float previous = window.GetMagnification();
    if (magnification > previous - 1e-6f && magnification < previous + 1e-6f) {
        return;
    }
    window.SetMagnification(magnification);
    }

std::string& pendingCapturePath() {
    static std::string path;
    return path;
}

bool hasPngExtension(const std::string& path) {
    if (path.size() < 4) {
        return false;
    }
    std::string ext = path.substr(path.size() - 4);
    for (char& c : ext) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return ext == ".png";
}

bool writeBytesToFile(const std::vector<unsigned char>& bytes,
                      const std::string& path) {
    if (bytes.empty()) {
        return false;
    }
    if (std::FILE* file = std::fopen(path.c_str(), "wb")) {
        const std::size_t written =
            std::fwrite(bytes.data(), 1, bytes.size(), file);
        const bool closed = (std::fclose(file) == 0);
        if (written == bytes.size() && closed) {
            return true;
        }
        LogWarn("写文件不完整（fwrite 短写），改用 SDL 文件层再试一次："
                         + path);
    }

    SDL_IOStream* stream = SDL_IOFromFile(path.c_str(), "wb");
    if (stream == nullptr) {
        LogError("写文件失败：" + path + "：" + std::string(SDL_GetError()));
        return false;
    }
    const std::size_t written = SDL_WriteIO(stream, bytes.data(), bytes.size());
    const bool flushed = SDL_FlushIO(stream);
    SDL_CloseIO(stream);
    if (written != bytes.size() || !flushed) {
        LogError("写文件不完整（SDL 文件层）：" + path);
        return false;
    }
    return true;
}

struct MemorySink {
    std::vector<unsigned char> bytes;
    std::size_t position = 0;
};

Sint64 SDLCALL sinkSize(void* userdata) {
    return static_cast<Sint64>(static_cast<MemorySink*>(userdata)->bytes.size());
}

Sint64 SDLCALL sinkSeek(void* userdata, Sint64 offset, SDL_IOWhence whence) {
    MemorySink& sink = *static_cast<MemorySink*>(userdata);
    const Sint64 size = static_cast<Sint64>(sink.bytes.size());
    Sint64 base = 0;
    switch (whence) {
        case SDL_IO_SEEK_SET:
            base = 0;
            break;
        case SDL_IO_SEEK_CUR:
            base = static_cast<Sint64>(sink.position);
            break;
        case SDL_IO_SEEK_END:
            base = size;
            break;
        default:
            return -1;
    }
    const Sint64 target = base + offset;
    if (target < 0) {
        return -1;
    }
    sink.position = static_cast<std::size_t>(target);
    return target;
}

size_t SDLCALL sinkRead(void* , void* , size_t ,
                        SDL_IOStatus* status) {
    *status = SDL_IO_STATUS_READONLY;
    return 0;
}

size_t SDLCALL sinkWrite(void* userdata, const void* ptr, size_t size,
                         SDL_IOStatus* status) {
    MemorySink& sink = *static_cast<MemorySink*>(userdata);
    if (size == 0) {
        return 0;
    }
    if (sink.position + size > sink.bytes.size()) {
        sink.bytes.resize(sink.position + size);
    }
    std::memcpy(sink.bytes.data() + sink.position, ptr, size);
    sink.position += size;
    *status = SDL_IO_STATUS_READY;
    return size;
}

bool SDLCALL sinkFlush(void* , SDL_IOStatus* status) {
    *status = SDL_IO_STATUS_READY;
    return true;
}

bool SDLCALL sinkClose(void* ) { return true; }

bool writeRendererImage(SDL_Renderer* renderer, const std::string& path) {
    if (renderer == nullptr || path.empty()) {
        return false;
    }

    SDL_SetRenderLogicalPresentation(renderer, 0, 0,
                                     SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_Surface* shot = SDL_RenderReadPixels(renderer, nullptr);
    SDL_SetRenderLogicalPresentation(renderer, InkingConfig::GetDesignWidth(),
                                     InkingConfig::GetDesignHeight(),
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    if (shot == nullptr) {
        LogError("截图失败（读像素）：" + std::string(SDL_GetError()));
        return false;
    }

    MemorySink sink;
    SDL_IOStreamInterface iface{};
    iface.version = sizeof(iface);
    iface.size = sinkSize;
    iface.seek = sinkSeek;
    iface.read = sinkRead;
    iface.write = sinkWrite;
    iface.flush = sinkFlush;
    iface.close = sinkClose;

    SDL_IOStream* stream = SDL_OpenIO(&iface, &sink);
    if (stream == nullptr) {
        LogError("截图失败（建内存流）：" + std::string(SDL_GetError()));
        SDL_DestroySurface(shot);
        return false;
    }

    bool encoded = false;
    if (hasPngExtension(path)) {
#if SDL_VERSION_ATLEAST(3, 4, 0)
        encoded = SDL_SavePNG_IO(shot, stream, false);
#else
        LogError("这个 SDL 版本没有 PNG 保存能力（需要 3.4+），请改用 .bmp："
                          + path);
        SDL_CloseIO(stream);
        SDL_DestroySurface(shot);
        return false;
#endif
    } else {
        encoded = SDL_SaveBMP_IO(shot, stream, false);
    }
    SDL_CloseIO(stream);
    SDL_DestroySurface(shot);

    if (!encoded) {
        LogError("截图编码失败：" + path + "：" + std::string(SDL_GetError()));
        return false;
    }

    return writeBytesToFile(sink.bytes, path);
}

void paintBackdrop(SDL_Renderer* renderer, std::uint32_t color) {
    if (renderer == nullptr || color == 0u) {
        return;
    }

    int outWidth = 0;
    int outHeight = 0;
    if (!SDL_GetRenderOutputSize(renderer, &outWidth, &outHeight)
        || outWidth <= 0 || outHeight <= 0) {
        LogError("背景板：读不到输出尺寸，这一帧跳过");
        return;
    }

    SDL_SetRenderLogicalPresentation(renderer, 0, 0,
                                     SDL_LOGICAL_PRESENTATION_DISABLED);
    SDL_SetRenderViewport(renderer, nullptr);
    SDL_SetRenderClipRect(renderer, nullptr);

    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>((color >> 16) & 0xFFu),
                           static_cast<Uint8>((color >> 8) & 0xFFu),
                           static_cast<Uint8>(color & 0xFFu),
                           static_cast<Uint8>((color >> 24) & 0xFFu));
    const SDL_FRect whole{0.0f, 0.0f, static_cast<float>(outWidth),
                          static_cast<float>(outHeight)};
    SDL_RenderFillRect(renderer, &whole);

    SDL_SetRenderLogicalPresentation(renderer, InkingConfig::GetDesignWidth(),
                                     InkingConfig::GetDesignHeight(),
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
}

void drawFrame(WindowState& s, const InkingMouseInput& mouse,
               std::uint32_t background, std::uint32_t backdrop) {
    SDL_Renderer* renderer = s.renderer;

    if (renderer == nullptr) {
        return;
    }

    SDL_SetRenderDrawColor(renderer,
                           static_cast<Uint8>((background >> 16) & 0xFFu),
                           static_cast<Uint8>((background >> 8) & 0xFFu),
                           static_cast<Uint8>(background & 0xFFu),
                           static_cast<Uint8>((background >> 24) & 0xFFu));
    SDL_RenderClear(renderer);

    paintBackdrop(renderer, backdrop);

    InkingSceneLibrary::RenderScene(renderer);

    if (!pendingCapturePath().empty()) {
        const std::string path = pendingCapturePath();
        pendingCapturePath().clear();
        if (writeRendererImage(renderer, path)) {
            LogInfo("已截图：" + path);
        }
    }

    if (s.rendererReady) {
        const InkingMousePoint& point = mouse.GetState().design;
        constexpr float kCursorSize = 16.0f;
        const SDL_FRect cursor{point.x - kCursorSize * 0.5f,
                               point.y - kCursorSize * 0.5f,
                               kCursorSize, kCursorSize};
        SDL_SetRenderDrawColor(renderer, 240, 200, 80, 255);
        SDL_RenderFillRect(renderer, &cursor);
    }

    SDL_RenderPresent(renderer);
}

void runFrameTasks(WindowState& s) {
    if (s.frameTasks.empty()) {
        return;
    }
    std::vector<WindowState::FrameTask> due;
    for (std::size_t i = 0; i < s.frameTasks.size();) {
        WindowState::FrameTask& task = s.frameTasks[i];
        --task.framesLeft;
        if (task.framesLeft <= 0) {
            due.push_back(std::move(task));
            s.frameTasks.erase(s.frameTasks.begin()
                               + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
    for (WindowState::FrameTask& task : due) {
        if (task.action) {
            task.action();
        }
    }
}

void warnIfBackgroundAlphaIgnored(std::uint32_t background, bool transparent) {
    static bool warned = false;

    const bool translucent = ((background >> 24) & 0xFFu) != 0xFFu;
    if (!translucent || transparent) {

        warned = false;
        return;
    }
    if (warned) {
        return;
    }
    warned = true;

    LogWarn("window.background 的 alpha < 255，但窗口不是透明窗口"
        "（window.transparent = false）：桌面透不出来，这一笔仍会以同色"
        "不透明底渲染。要真透明请设 window.transparent = true");
}

SDL_Cursor* cursorFor(WindowState& s, InkingCursorShape shape) {
    const auto index = static_cast<std::size_t>(shape);
    if (index >= InkingCursorShapeCount) {
        return nullptr;
    }
    if (s.cursors[index] == nullptr) {
        SDL_SystemCursor id = SDL_SYSTEM_CURSOR_DEFAULT;
        switch (shape) {
            case InkingCursorShape::Hand:
                id = SDL_SYSTEM_CURSOR_POINTER;
                break;
            case InkingCursorShape::Text:
                id = SDL_SYSTEM_CURSOR_TEXT;
                break;
            case InkingCursorShape::Crosshair:
                id = SDL_SYSTEM_CURSOR_CROSSHAIR;
                break;
            case InkingCursorShape::Default:
            default:
                id = SDL_SYSTEM_CURSOR_DEFAULT;
                break;
        }
        s.cursors[index] = SDL_CreateSystemCursor(id);
    }
    return s.cursors[index];
}

void applyCursor(WindowState& s) {
    if (s.window == nullptr) {
        return;
    }
    InkingCursorShape shape = InkingCursorShape::Default;
    if (InkingScene* scene = InkingSceneLibrary::GetActiveScene()) {
        if (InkingWidget* hovered = scene->GetHoveredNode()) {
            shape = hovered->GetCursorShape();
        }
    }
    if (s.cursorApplied && shape == s.appliedCursor) {
        return;
    }
    SDL_SetCursor(cursorFor(s, shape));
    s.appliedCursor = shape;
    s.cursorApplied = true;
    ++s.cursorUpdates;
}

}

InkingWindow& InkingWindow::Instance() noexcept {
    static InkingWindow* inst = new InkingWindow();
    return *inst;
}

InkingWindow::InkingWindow()
    : InkingWidget(nullptr, rootAnchorData(), Tag::Window) {
    Init();
}

bool InkingWindow::stepFrame() {
    WindowState& s = state();
    InkingMouseInput& mouse = _mouseInput;
    InkingKeyboardInput& keyboard = _keyboardInput;
    InkingWindow& window = *this;

    if (!s.pumpReady) {
        s.previousFrame = std::chrono::steady_clock::now();
        s.start = s.previousFrame;
        s.pumpReady = true;

        s.timeline.SetLogicCallback([](double fixedStep) {

            if (InkingScene* scene = InkingSceneLibrary::GetActiveScene()) {
                scene->TickLogic(fixedStep);
            }
        });

        s.timeline.SetFrameCallback([](double delta) {
            if (InkingScene* scene = InkingSceneLibrary::GetActiveScene()) {
                scene->TickFrame(delta);
            }
        });
    }

    bool running = pumpEvents(s, mouse, keyboard, window);

    window.DispatchShortcuts(keyboard);

    if (window.IsCloseRequested()) {
        LogInfo("收到关窗请求（自绘标题栏 / 业务代码）");
        running = false;
    }

    InkingSceneLibrary::DrainPreloadCompletions();

    syncMagnification(s, window);

    dispatchPointer(s, mouse);

    dispatchKeyboard(keyboard);

    applyCursor(s);

    const auto now = std::chrono::steady_clock::now();
    const double measuredDelta =
        std::chrono::duration<double>(now - s.previousFrame).count();
    s.previousFrame = now;

    const float fixedDelta = window.GetFixedDelta();
    const double deltaSeconds =
        fixedDelta > 0.0f ? static_cast<double>(fixedDelta) : measuredDelta;

    s.timeline.Advance(deltaSeconds);

    InkingAudioTick(static_cast<float>(deltaSeconds));

    warnIfBackgroundAlphaIgnored(window.GetBackgroundColor(),
                                 InkingConfig::Transparent());

    drawFrame(s, mouse, window.GetBackgroundColor(),
              window.GetBackdropColor());

    if (InkingScene* scene = InkingSceneLibrary::GetActiveScene()) {
        scene->ConsumeFrameDirty();
    }

        // 回补点(文件拖放): 新 Scene 增加文件拖放派发接口后在此做帧末一次性派发

    mouse.ResetFrameFlags();

    keyboard.ResetFrameFlags();

    runFrameTasks(s);

    InkingSceneLibrary::CommitPendingDestructions();

    if (!s.vsyncActive && fixedDelta <= 0.0f) {
        std::this_thread::sleep_for(kFrameInterval);
    }

    const bool autoQuit = SDL_getenv("INK_AUTOQUIT") != nullptr;
    if (autoQuit
        && std::chrono::steady_clock::now() - s.start > AutoQuitDuration()) {
        running = false;
    }

    return running;
}

InkingScene* InkingWindow::GetCurrentScene() const {

    return InkingSceneLibrary::GetActiveScene();
}

int InkingWindow::GetWindowWidth() const noexcept {
    return _windowWidth;
}

int InkingWindow::GetWindowHeight() const noexcept {
    return _windowHeight;
}

bool InkingWindow::SetWindowWidth(int width) {
    if (width <= 0) {
        LogError("宽度必须为正数：" + std::to_string(width));
        return false;
    }

    _windowWidth = width;

    WindowState& s = state();
    if (s.window) {
        SDL_SetWindowSize(s.window, _windowWidth, _windowHeight);

    }

        return true;
}

bool InkingWindow::SetWindowHeight(int height) {
    if (height <= 0) {
        LogError("高度必须为正数：" + std::to_string(height));
        return false;
    }

    _windowHeight = height;

    WindowState& s = state();
    if (s.window) {
        SDL_SetWindowSize(s.window, _windowWidth, _windowHeight);

    }

        return true;
}

bool InkingWindow::SetBorderless(bool borderless) {
    if (_borderless == borderless) {
        return false;
    }
    _borderless = borderless;

    WindowState& s = state();
    if (s.window != nullptr) {

        if (!SDL_SetWindowBordered(s.window, !_borderless)) {
            LogWarn(std::string("SDL_SetWindowBordered 失败：")
                             + SDL_GetError());
        } else if (_borderless) {

            RequestNoDwmFrame(s.window);
        }
    }
    LogInfo(std::string("无边框窗口 = ") + (_borderless ? "开" : "关"));
    return true;
}

bool InkingWindow::IsBorderless() const noexcept { return _borderless; }

bool InkingWindow::SetAlwaysOnTop(bool alwaysOnTop) {
    if (_alwaysOnTop == alwaysOnTop) {
        return false;
    }
    _alwaysOnTop = alwaysOnTop;

    WindowState& s = state();
    if (s.window != nullptr) {
        if (!SDL_SetWindowAlwaysOnTop(s.window, _alwaysOnTop)) {
            LogWarn(std::string("SDL_SetWindowAlwaysOnTop 失败：")
                             + SDL_GetError());
        }
    }
    LogInfo(std::string("窗口置顶 = ") + (_alwaysOnTop ? "开" : "关"));
    return true;
}

bool InkingWindow::IsAlwaysOnTop() const noexcept { return _alwaysOnTop; }

int InkingWindow::GetWindowX() const noexcept { return _windowX; }

int InkingWindow::GetWindowY() const noexcept { return _windowY; }

void InkingWindow::MoveWindowBy(int dx, int dy) {
    if (dx == 0 && dy == 0) {
        return;
    }

    _windowX += dx;
    _windowY += dy;

    WindowState& s = state();
    if (s.window != nullptr) {
        SDL_SetWindowPosition(s.window, _windowX, _windowY);
    }
    }

void InkingWindow::MinimizeWindow() {
    WindowState& s = state();
    if (s.window == nullptr) {
        return;
    }
    if (!SDL_MinimizeWindow(s.window)) {
        LogWarn(std::string("SDL_MinimizeWindow 失败：") + SDL_GetError());
    }
}

void InkingWindow::RequestClose() {
    if (_exitConfirm && !_exitConfirm()) {
        LogInfo("退出请求被确认回调否决，主循环继续");
        return;
    }
    _closeRequested = true;
}

void InkingWindow::RequestClose(int exitCode) {
    if (_exitConfirm && !_exitConfirm()) {
        LogInfo("退出请求被确认回调否决，主循环继续");
        return;
    }
    _exitCode = exitCode;
    _closeRequested = true;
}

int InkingWindow::GetExitCode() const noexcept { return _exitCode; }

std::uint64_t InkingWindow::GetCursorUpdateCount() const noexcept {
    return state().cursorUpdates;
}

void InkingWindow::SetExitConfirmHandler(std::function<bool()> handler) {
    _exitConfirm = std::move(handler);
}

bool InkingWindow::IsCloseRequested() const noexcept { return _closeRequested; }

bool InkingWindow::SetFullscreen(bool fullscreen) {
    if (_fullscreen == fullscreen) {
        return false;
    }
    _fullscreen = fullscreen;

    WindowState& s = state();
    if (s.window != nullptr) {
        if (!SDL_SetWindowFullscreen(s.window, fullscreen)) {
            LogWarn(std::string("SDL_SetWindowFullscreen 失败：")
                             + SDL_GetError());
        }
    }

    LogInfo(std::string("全屏 = ") + (fullscreen ? "开" : "关"));
    fullscreenChanged.Emit(_fullscreen);
    return true;
}

bool InkingWindow::IsFullscreen() const noexcept { return _fullscreen; }

void InkingWindow::ToggleFullscreen() { SetFullscreen(!_fullscreen); }

float InkingWindow::maxUsableZoom() const noexcept {

    if (SDL_WasInit(SDL_INIT_VIDEO) == 0) {
        return kMaxZoom;
    }

    WindowState& s = state();
    SDL_DisplayID display = 0;
    if (s.window != nullptr) {
        display = SDL_GetDisplayForWindow(s.window);
    }
    if (display == 0) {
        display = SDL_GetPrimaryDisplay();
    }

    SDL_Rect usable{};
    if (display == 0 || !SDL_GetDisplayUsableBounds(display, &usable)
        || usable.w <= 0 || usable.h <= 0) {
        return kMaxZoom;
    }

    const float byWidth =
        static_cast<float>(usable.w) / static_cast<float>(InkingConfig::GetDesignWidth());
    const float byHeight =
        static_cast<float>(usable.h) / static_cast<float>(InkingConfig::GetDesignHeight());
    const float fit = byWidth < byHeight ? byWidth : byHeight;
    return fit < kMaxZoom ? fit : kMaxZoom;
}

std::vector<float> InkingWindow::GetZoomLadder() const {
    const float ceiling = maxUsableZoom();
    const WindowState& s = state();
    std::vector<float> ladder;
    const std::vector<float> fallback(std::begin(kZoomCandidates), std::end(kZoomCandidates));
    const std::vector<float>& source = s.zoomCandidates.empty() ? fallback : s.zoomCandidates;
    for (const float candidate : source) {
        if (!(candidate > 0.0f) || candidate < kMinZoom - 1e-4f || candidate > ceiling + 1e-4f) {
            continue;
        }
        ladder.push_back(candidate);
    }
    if (ladder.empty()) {

        ladder.push_back(ceiling < kMinZoom ? kMinZoom : ceiling);
    }
    return ladder;
}

float InkingWindow::effectiveZoom() const noexcept {
    WindowState& s = state();
    int width = 0;
    int height = 0;
    if (s.window != nullptr && SDL_GetWindowSize(s.window, &width, &height)
        && width > 0 && height > 0) {
        const float sx = static_cast<float>(width)
                       / static_cast<float>(InkingConfig::GetDesignWidth());
        const float sy = static_cast<float>(height)
                       / static_cast<float>(InkingConfig::GetDesignHeight());
        return sx < sy ? sx : sy;
    }
    return _zoom;
}

void InkingWindow::applyZoom(float zoom) {
    _zoom = zoom;

    const int newWidth =
        static_cast<int>(std::lround(static_cast<float>(InkingConfig::GetDesignWidth()) * zoom));
    const int newHeight =
        static_cast<int>(std::lround(static_cast<float>(InkingConfig::GetDesignHeight()) * zoom));
    const int safeWidth = newWidth > 0 ? newWidth : 1;
    const int safeHeight = newHeight > 0 ? newHeight : 1;

    WindowState& s = state();
    if (s.window != nullptr) {

        int oldX = 0;
        int oldY = 0;
        int oldWidth = 0;
        int oldHeight = 0;
        SDL_GetWindowPosition(s.window, &oldX, &oldY);
        SDL_GetWindowSize(s.window, &oldWidth, &oldHeight);
        const int centerX = oldX + oldWidth / 2;
        const int centerY = oldY + oldHeight / 2;

        SDL_SetWindowSize(s.window, safeWidth, safeHeight);

        int newX = centerX - safeWidth / 2;
        int newY = centerY - safeHeight / 2;

        SDL_Rect usable{};
        const SDL_DisplayID display = SDL_GetDisplayForWindow(s.window);
        if (display != 0 && SDL_GetDisplayUsableBounds(display, &usable)) {
            const int maxX = usable.x + usable.w - safeWidth;
            const int maxY = usable.y + usable.h - safeHeight;
            if (safeWidth >= usable.w) {
                newX = usable.x;
            } else {
                if (newX < usable.x) newX = usable.x;
                if (newX > maxX) newX = maxX;
            }
            if (safeHeight >= usable.h) {
                newY = usable.y;
            } else {
                if (newY < usable.y) newY = usable.y;
                if (newY > maxY) newY = maxY;
            }
        }
        SDL_SetWindowPosition(s.window, newX, newY);

        SDL_GetWindowPosition(s.window, &_windowX, &_windowY);
    }

    _windowWidth = safeWidth;
    _windowHeight = safeHeight;

    }

bool InkingWindow::SetZoom(float zoom) {
    if (!(zoom > 0.0f)) {
        LogError("缩放必须是正数：" + std::to_string(zoom));
        return false;
    }
    if (IsFullscreen()) {

                return false;
    }

    const std::vector<float> ladder = GetZoomLadder();
    float target = ladder.front();
    for (const float candidate : ladder) {
        if (std::fabs(candidate - zoom) < std::fabs(target - zoom)) {
            target = candidate;
        }
    }

    WindowState& s = state();
    const int expectedWidth =
        static_cast<int>(std::lround(static_cast<float>(InkingConfig::GetDesignWidth()) * target));
    const int expectedHeight = static_cast<int>(
        std::lround(static_cast<float>(InkingConfig::GetDesignHeight()) * target));

    bool sameAsRecorded = std::fabs(target - _zoom) < 1e-4f;
    if (s.window != nullptr) {
        int width = 0;
        int height = 0;
        SDL_GetWindowSize(s.window, &width, &height);
        sameAsRecorded = sameAsRecorded && width == expectedWidth
                      && height == expectedHeight;
    }
    if (sameAsRecorded) {
        return false;
    }

    applyZoom(target);
    return true;
}

bool InkingWindow::ZoomBy(int steps) {
    if (steps == 0) {
        return false;
    }
    const std::vector<float> ladder = GetZoomLadder();
    if (ladder.empty()) {
        return false;
    }

    const float current = effectiveZoom();
    std::size_t nearest = 0;
    float best = std::fabs(ladder.front() - current);
    for (std::size_t i = 1; i < ladder.size(); ++i) {
        const float distance = std::fabs(ladder[i] - current);
        if (distance < best) {
            best = distance;
            nearest = i;
        }
    }

    const long wanted = static_cast<long>(nearest) + static_cast<long>(steps);
    long clamped = wanted;
    if (clamped < 0) {
        clamped = 0;
    }
    if (clamped > static_cast<long>(ladder.size()) - 1) {
        clamped = static_cast<long>(ladder.size()) - 1;
    }

    if (clamped == static_cast<long>(nearest)
        && std::fabs(ladder[static_cast<std::size_t>(clamped)] - current)
               < 1e-3f) {
        return false;
    }
    return SetZoom(ladder[static_cast<std::size_t>(clamped)]);
}

float InkingWindow::GetZoom() const noexcept { return _zoom; }

void InkingWindow::SetBackgroundColor(std::uint32_t argb) noexcept {

    _backgroundColor = argb;
}

std::uint32_t InkingWindow::GetBackgroundColor() const noexcept {
    return _backgroundColor;
}

void InkingWindow::SetBackdrop(std::uint32_t argb, const char*) noexcept {
    _backdropColor = argb;
}

std::uint32_t InkingWindow::GetBackdropColor() const noexcept {
    return _backdropColor;
}

bool InkingWindow::SetRoundedCorners(bool rounded) {
    _roundedCorners = rounded;
    return RequestRoundedCorners(state().window, _roundedCorners);
}

bool InkingWindow::IsRoundedCornersRequested() const noexcept {
    return _roundedCorners;
}

bool InkingWindow::HasWindow() const noexcept { return state().window != nullptr; }

bool InkingWindow::RequestCapture(const std::string& path) {
    if (path.empty()) {
        LogError("截图路径为空");
        return false;
    }

    if (state().renderer == nullptr) {
        LogError("没有渲染器（窗口没打开或已关闭），无法截图：" + path);
        return false;
    }
    pendingCapturePath() = path;
    return true;
}

bool InkingWindow::Capture(const std::string& path) {
    if (path.empty()) {
        LogError("截图路径为空");
        return false;
    }
    if (state().renderer == nullptr) {
        LogError("没有渲染器（窗口没打开或已关闭），无法截图：" + path);
        return false;
    }
    return writeRendererImage(state().renderer, path);
}

bool InkingWindow::HasPendingCapture() const noexcept {
    return !pendingCapturePath().empty();
}

std::string resolveSceneName(const std::string& sceneName) {
    if (!sceneName.empty()) {
        return sceneName;
    }
    const char* startup = InkingConfig::StartupScene();
    return startup != nullptr ? std::string(startup) : std::string();
}

bool showSceneByName(const std::string& sceneName, bool withPreload) {
    if (sceneName.empty()) {
        InkingSceneLibrary::SetActiveScene(nullptr);
        return false;
    }

    InkingScene* scene = InkingSceneLibrary::FindScene(sceneName);
    if (scene == nullptr) {
        LogWarn("找不到场景：" + sceneName);
        return false;
    }

    if (withPreload) {
        scene->PreloadNow();
    }

    InkingSceneLibrary::SetActiveScene(scene);
    return true;
}

int InkingWindow::Show(const std::string& sceneName) {
    WindowState& s = state();
    const std::string target = resolveSceneName(sceneName);

    if (s.open) {

        s.sceneName = target;
        showSceneByName(target, true);
        LogInfo("窗口已经打开，切换场景：" + target);
        return _exitCode;
    }

    if (!Open(target)) {
        return _exitCode;
    }

    if (const char* capturePath = SDL_getenv("INK_CAPTURE")) {
        if (capturePath[0] != '\0' && s.renderer != nullptr) {
            pendingCapturePath() = capturePath;
        }
    }
    while (stepFrame()) {
    }

    LogInfo("主循环退出，释放窗口");
    Close();

    return _exitCode;
}

void InkingWindow::Init() {
    _borderless = InkingConfig::Borderless();
    _alwaysOnTop = InkingConfig::AlwaysOnTop();
    _roundedCorners = InkingConfig::RoundedCorners();
    _fullscreen = InkingConfig::IsFullScreen();
    _backgroundColor = InkingConfig::Background();
    _backdropColor = InkingConfig::Backdrop();

    WindowState& s = state();
    const unsigned int count = InkingConfig::ZoomLevelCount();
    const float* levels = InkingConfig::ZoomLevels();
    s.zoomCandidates.clear();
    if (count > 0 && levels != nullptr) {
        for (unsigned int i = 0; i < count; ++i) {
            const float value = levels[i];
            if (value > 0.0f && value <= 100.0f) {
                bool dup = false;
                for (float existing : s.zoomCandidates) {
                    if (std::fabs(existing - value) < 1e-4f) {
                        dup = true;
                        break;
                    }
                }
                if (!dup) {
                    s.zoomCandidates.push_back(value);
                }
            }
        }
        std::sort(s.zoomCandidates.begin(), s.zoomCandidates.end());
    }
}

bool InkingWindow::Open(const std::string& sceneName) {
    WindowState& s = state();
    const std::string target = resolveSceneName(sceneName);

    if (s.open) {

        s.sceneName = target;
        showSceneByName(target, true);
        return true;
    }

    _closeRequested = false;
    _exitCode = 0;

    if (!SDL_Init(SDL_INIT_VIDEO)) {
        LogError(std::string("SDL_Init 失败：") + SDL_GetError());
        return false;
    }

    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");

    const SDL_WindowFlags windowFlags =
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
        | (_borderless ? SDL_WINDOW_BORDERLESS : 0)
        | (InkingConfig::Transparent() ? SDL_WINDOW_TRANSPARENT : 0)
        | (_alwaysOnTop ? SDL_WINDOW_ALWAYS_ON_TOP : 0);

    s.window = SDL_CreateWindow("InkingWindow", _windowWidth, _windowHeight,
                                windowFlags);
    if (!s.window) {
        LogError(std::string("SDL_CreateWindow 失败：") + SDL_GetError());
        SDL_Quit();
        return false;
    }

    _transparentApplied =
        InkingConfig::Transparent()
        && (SDL_GetWindowFlags(s.window) & SDL_WINDOW_TRANSPARENT) != 0;

    if (InkingConfig::Transparent() && !_transparentApplied) {
        LogWarn("window.transparent 请求了，但 SDL_WINDOW_TRANSPARENT 没有"
                     "进窗口标志：这个平台 / 视频驱动上背景不会真的透出桌面");
    }

    if (_borderless) {
        if (!SDL_SetWindowBordered(s.window, false)) {
            LogWarn(std::string("建窗后清标题栏失败：") + SDL_GetError());
        }

        RequestNoDwmFrame(s.window);
    }

    SDL_GetWindowPosition(s.window, &_windowX, &_windowY);

    if (_fullscreen) {
        if (!SDL_SetWindowFullscreen(s.window, true)) {
            LogWarn(std::string("建窗后进入全屏失败：") + SDL_GetError());
        }
    }

    const bool roundedApplied = RequestRoundedCorners(s.window, _roundedCorners);
    if (_roundedCorners && !roundedApplied) {
        LogWarn("窗口圆角：系统不支持或忽略了它（退回方角）");
    } else {
            }

    if (!SDL_StartTextInput(s.window)) {
        LogWarn(std::string("SDL_StartTextInput 失败，文本输入（含输入法）"
                                 "不会工作：") + SDL_GetError());
    }

    s.renderer = SDL_CreateRenderer(s.window, nullptr);
    s.rendererReady = (s.renderer != nullptr);
    if (!s.rendererReady) {
        LogWarn(std::string("SDL_CreateRenderer 失败，降级为无渲染：")
                         + SDL_GetError());
    } else {

        SDL_SetRenderLogicalPresentation(
            s.renderer,
            InkingConfig::GetDesignWidth(),
            InkingConfig::GetDesignHeight(),
            SDL_LOGICAL_PRESENTATION_LETTERBOX);

        SDL_SetRenderDrawBlendMode(s.renderer, SDL_BLENDMODE_BLEND);

        s.vsyncActive = SDL_SetRenderVSync(s.renderer, 1);
        if (s.vsyncActive) {
                    } else {
            LogWarn(std::string("vsync 没接上，退回固定节流：")
                             + SDL_GetError());
        }

        if (_transparentApplied) {
            const char* rawName = SDL_GetStringProperty(
                SDL_GetRendererProperties(s.renderer),
                SDL_PROP_RENDERER_NAME_STRING, "");
            const std::string rendererName = rawName != nullptr ? rawName : "";
            if (rendererName == "software" || rendererName == "direct3d12") {
                LogWarn("window.transparent 在 " + rendererName
                                 + " 后端上不会生效（SDL 只在 D3D11 / 部分 Vulkan "
                                   "后端支持透明 swapchain）：背景仍会是不透明的");
            }
        }
    }

    SetMagnification(letterboxMagnification(s.window));

    (void)InkingAudioInit();

    s.open = true;
    s.sceneName = target;

    showSceneByName(target, true);

    LogInfo("窗口已打开 " + std::to_string(_windowWidth) + "x"
                     + std::to_string(_windowHeight)
                     + "，设计尺寸 " + std::to_string(InkingConfig::GetDesignWidth()) + "x"
                     + std::to_string(InkingConfig::GetDesignHeight())
                     + "，展示倍率 " + std::to_string(GetMagnification())
                     + "，场景：" + target);

    s.pumpReady = false;
    s.frameTasks.clear();
    return true;
}

bool InkingWindow::PumpOnce() {
    WindowState& s = state();

    if (!s.open) {

        if (!Open("")) {
            return false;
        }
    }

    const bool running = stepFrame();
    if (!running) {

        Close();
    }
    return running;
}

void InkingWindow::DispatchShortcuts(InkingKeyboardInput& keyboard) {
    InkingShortcutRegistry::Instance().Dispatch(keyboard);
}

void InkingWindow::Close() {
    WindowState& s = state();
    InkingAudioShutdown();
    if (s.renderer != nullptr) {
        // 缓存契约：全局文字/图集缓存同一时刻只属于一台渲染器，销毁渲染器前必须先 ReleaseText()
        inking_detail::ReleaseText();
        inking_detail::NotifyRendererDestroying(s.renderer);
        SDL_DestroyRenderer(s.renderer);
        s.renderer = nullptr;
    }
    s.rendererReady = false;

    if (s.window != nullptr) {
        SDL_DestroyWindow(s.window);
        s.window = nullptr;
    }

    for (SDL_Cursor*& cursor : s.cursors) {
        if (cursor != nullptr) {
            SDL_DestroyCursor(cursor);
            cursor = nullptr;
        }
    }
    s.cursorApplied = false;
    s.appliedCursor = InkingCursorShape::Default;
    _transparentApplied = false;

    if (s.open) {
        SDL_Quit();
        s.open = false;
    }

    s.sceneName.clear();
}

int InkingWindow::RunFrames(int frameCount) {
    int ran = 0;
    for (int i = 0; i < frameCount; ++i) {
        if (!PumpOnce()) {
            break;
        }
        ++ran;
    }
    return ran;
}

void InkingWindow::RunAfterFrames(int frames, std::function<void()> task) {
    if (!task) {
        return;
    }

    const int wait = frames > 0 ? frames : 1;
    state().frameTasks.push_back({wait, std::move(task)});
}

void InkingWindow::SetFixedDelta(float seconds) {
    _fixedDelta = seconds > 0.0f ? seconds : 0.0f;
}

float InkingWindow::GetFixedDelta() const noexcept { return _fixedDelta; }

bool InkingWindow::RenderToPicture(const std::string& path, int width, int height,
                                   const std::string& sceneName) {
    if (path.empty() || width <= 0 || height <= 0) {
        LogError("RenderToPicture：参数非法（路径空 / 宽高非正）：" + path);
        return false;
    }

    SDL_Surface* target =
        SDL_CreateSurface(width, height, SDL_PIXELFORMAT_ARGB8888);
    if (target == nullptr) {
        LogError("RenderToPicture：建目标位图失败：" + std::string(SDL_GetError()));
        return false;
    }
    SDL_Renderer* renderer = SDL_CreateSoftwareRenderer(target);
    if (renderer == nullptr) {
        LogError("RenderToPicture：建软渲染器失败：" + std::string(SDL_GetError()));
        SDL_DestroySurface(target);
        return false;
    }

    // 缓存契约：切到临时软渲染器前先释放主窗口缓存（此时主窗口渲染器仍活着，
    // 能正常 SDL_DestroyTexture；否则切渲染器时只能清表不销毁，主窗口纹理泄漏）
    inking_detail::ReleaseText();

    SDL_SetRenderLogicalPresentation(renderer, InkingConfig::GetDesignWidth(),
                                     InkingConfig::GetDesignHeight(),
                                     SDL_LOGICAL_PRESENTATION_LETTERBOX);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);

    const std::uint32_t bg = Instance().GetBackgroundColor();
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>((bg >> 16) & 0xFFu),
                           static_cast<Uint8>((bg >> 8) & 0xFFu),
                           static_cast<Uint8>(bg & 0xFFu),
                           static_cast<Uint8>((bg >> 24) & 0xFFu));
    SDL_RenderClear(renderer);

    paintBackdrop(renderer, Instance().GetBackdropColor());

    InkingScene* previous = InkingSceneLibrary::GetActiveScene();
    InkingScene* wanted =
        sceneName.empty() ? previous : InkingSceneLibrary::FindScene(sceneName);
    if (wanted != nullptr) {
        InkingSceneLibrary::SetActiveScene(wanted);
    }
    const bool rendered = InkingSceneLibrary::RenderScene(renderer);
    if (wanted != nullptr && wanted != previous) {
        InkingSceneLibrary::SetActiveScene(previous);
    }

    const bool saved = rendered && writeRendererImage(renderer, path);

    // 缓存契约：销毁渲染器前先释放本轮的图集/纹理，避免把死句柄留在表里
    // 代价：截图后下一帧主窗口文字纹理会重烘一次，属预期行为
    inking_detail::ReleaseText();
    inking_detail::NotifyRendererDestroying(renderer);
    SDL_DestroyRenderer(renderer);
    SDL_DestroySurface(target);
    return saved;
}
