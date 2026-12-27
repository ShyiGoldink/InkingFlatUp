#include <input/KeyboardInput.h>

#include <SDL3/SDL.h>

#include <algorithm>

namespace {

void ReadModifiers(std::uint16_t mod, bool& shift, bool& ctrl, bool& alt,
                   bool& super) {
    shift = (mod & SDL_KMOD_SHIFT) != 0;
    ctrl = (mod & SDL_KMOD_CTRL) != 0;
    alt = (mod & SDL_KMOD_ALT) != 0;
    super = (mod & SDL_KMOD_GUI) != 0;
}

}  // namespace

bool InkingKeyboardState::IsKeyDown(std::int32_t key) const noexcept {
    return std::any_of(_down.begin(), _down.end(),
                       [key](const DownKey& down) { return down.key == key; });
}

bool InkingKeyboardState::IsScancodeDown(std::int32_t scancode) const noexcept {
    return std::any_of(
        _down.begin(), _down.end(),
        [scancode](const DownKey& down) { return down.scancode == scancode; });
}

void InkingKeyboardState::Press(std::int32_t key, std::int32_t scancode) noexcept {
    if (!IsKeyDown(key)) {
        _down.push_back(DownKey{key, scancode});
    }
}

void InkingKeyboardState::Release(std::int32_t key) noexcept {
    _down.erase(std::remove_if(_down.begin(), _down.end(),
                               [key](const DownKey& down) {
                                   return down.key == key;
                               }),
                _down.end());
}

void InkingKeyboardState::SetModifiers(bool shift, bool ctrl, bool alt,
                                 bool super) noexcept {
    _shift = shift;
    _ctrl = ctrl;
    _alt = alt;
    _super = super;
}

void InkingKeyboardInput::UpdateFromSDL(const union SDL_Event& event) {
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
            const bool isDown = event.type == SDL_EVENT_KEY_DOWN;
            const auto key = static_cast<std::int32_t>(event.key.key);
            const auto scancode = static_cast<std::int32_t>(event.key.scancode);

            bool shift = false;
            bool ctrl = false;
            bool alt = false;
            bool super = false;
            ReadModifiers(event.key.mod, shift, ctrl, alt, super);
            _state.SetModifiers(shift, ctrl, alt, super);

            InkingKeyInputEvent item;
            item.kind = isDown ? InkingKeyInputEvent::Kind::Down
                               : InkingKeyInputEvent::Kind::Up;
            item.key.key = key;
            item.key.scancode = scancode;
            item.key.repeat = event.key.repeat;
            item.key.shift = shift;
            item.key.ctrl = ctrl;
            item.key.alt = alt;
            item.key.super = super;
            _events.push_back(std::move(item));

            if (isDown) {
                _state.Press(key, scancode);
            } else {
                _state.Release(key);
            }
            break;
        }

        case SDL_EVENT_TEXT_INPUT: {
            if (event.text.text == nullptr || event.text.text[0] == '\0') {
                break;
            }
            InkingKeyInputEvent item;
            item.kind = InkingKeyInputEvent::Kind::Text;
            item.text = event.text.text;
            _events.push_back(std::move(item));
            break;
        }

        default:
            break;
    }
}

bool InkingKeyboardInput::ConsumeFrameEvent(std::size_t index) noexcept {
    if (index >= _events.size()) {
        return false;
    }
    // 按调用方持有的下标单条删除，调用方需倒序消费
    _events.erase(_events.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
}

void InkingKeyboardInput::ResetFrameFlags() noexcept {
    // 只清本帧事件，按住状态是跨帧的
    _events.clear();
}
