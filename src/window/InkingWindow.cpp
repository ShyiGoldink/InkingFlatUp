#include <window/InkingWindow.h>

#include <input/ShortcutRegistry.h>

namespace {
InkingAnchorData WindowRootData() {
    InkingAnchorData data;
    data.width = InkingConfig::GetDesignWidth();
    data.height = InkingConfig::GetDesignHeight();
    return data;
}
}

InkingWindow::InkingWindow()
    : InkingWidget(nullptr, WindowRootData(), Tag::Window) {}

void InkingWindow::DispatchShortcuts(InkingKeyboardInput& keyboard) {
    InkingShortcutRegistry::Instance().Dispatch(keyboard);
}
