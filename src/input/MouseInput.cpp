#include <input/MouseInput.h>

#include <SDL3/SDL.h>

void InkingMouseInput::UpdateFromSDL(const SDL_Event& event) {
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
            state_.position.x = static_cast<int>(event.motion.x);
            state_.position.y = static_cast<int>(event.motion.y);
            state_.moved = true;
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_DOWN: {
            // 来源只在左键按下的瞬间写入，移动事件不写，避免打断触摸长按。
            if (event.button.button == SDL_BUTTON_LEFT) {
                state_.source = InkingPointerSource::Mouse;
            }
            switch (event.button.button) {
                case SDL_BUTTON_LEFT:
                    state_.leftButtonDown = true;
                    break;
                case SDL_BUTTON_RIGHT:
                    state_.rightButtonDown = true;
                    break;
                case SDL_BUTTON_MIDDLE:
                    state_.middleButtonDown = true;
                    break;
                default:
                    break;
            }
            break;
        }

        case SDL_EVENT_MOUSE_BUTTON_UP: {
            switch (event.button.button) {
                case SDL_BUTTON_LEFT:
                    state_.leftButtonDown = false;
                    break;
                case SDL_BUTTON_RIGHT:
                    state_.rightButtonDown = false;
                    break;
                case SDL_BUTTON_MIDDLE:
                    state_.middleButtonDown = false;
                    break;
                default:
                    break;
            }
            break;
        }

        // 触摸只认第一根手指，取消与抬起同样释放指针。
        case SDL_EVENT_FINGER_DOWN: {
            if (touchActive_) {
                break;
            }
            touchActive_ = true;
            touchFinger_ = static_cast<std::int64_t>(event.tfinger.fingerID);
            state_.position.x = static_cast<int>(event.tfinger.x * windowWidth_);
            state_.position.y = static_cast<int>(event.tfinger.y * windowHeight_);
            state_.leftButtonDown = true;
            state_.moved = true;
            state_.source = InkingPointerSource::Touch;
            break;
        }

        case SDL_EVENT_FINGER_MOTION: {
            if (!touchActive_ ||
                static_cast<std::int64_t>(event.tfinger.fingerID) != touchFinger_) {
                break;
            }
            state_.position.x = static_cast<int>(event.tfinger.x * windowWidth_);
            state_.position.y = static_cast<int>(event.tfinger.y * windowHeight_);
            state_.moved = true;
            break;
        }

        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            if (!touchActive_ ||
                static_cast<std::int64_t>(event.tfinger.fingerID) != touchFinger_) {
                break;
            }
            state_.position.x = static_cast<int>(event.tfinger.x * windowWidth_);
            state_.position.y = static_cast<int>(event.tfinger.y * windowHeight_);
            state_.moved = true;
            state_.leftButtonDown = false;
            touchActive_ = false;
            touchFinger_ = 0;
            break;
        }

        case SDL_EVENT_MOUSE_WHEEL: {
            float dx = event.wheel.x;
            float dy = event.wheel.y;
            if (event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) {
                dx = -dx;
                dy = -dy;
            }
            state_.wheelX += dx;
            state_.wheelY += dy;
            // 滚轮事件不一定伴随移动事件，这里同步更新光标位置。
            state_.position.x = static_cast<int>(event.wheel.mouse_x);
            state_.position.y = static_cast<int>(event.wheel.mouse_y);
            break;
        }

        default:
            break;
    }
}

const InkingMouseState& InkingMouseInput::GetState() const noexcept {
    return state_;
}

void InkingMouseInput::SetDesignPosition(float x, float y) noexcept {
    state_.design.x = x;
    state_.design.y = y;
}

void InkingMouseInput::SetWindowSize(float width, float height) noexcept {
    windowWidth_ = width > 0.0f ? width : 0.0f;
    windowHeight_ = height > 0.0f ? height : 0.0f;
}

bool InkingMouseInput::IsTouchActive() const noexcept {
    return touchActive_;
}

std::int64_t InkingMouseInput::GetTouchFinger() const noexcept {
    return touchFinger_;
}

bool InkingMouseInput::IsLeftDown() const noexcept {
    return state_.leftButtonDown;
}

bool InkingMouseInput::IsRightDown() const noexcept {
    return state_.rightButtonDown;
}

bool InkingMouseInput::IsMiddleDown() const noexcept {
    return state_.middleButtonDown;
}

bool InkingMouseInput::IsMoved() const noexcept {
    return state_.moved;
}

float InkingMouseInput::GetWheelX() const noexcept {
    return state_.wheelX;
}

float InkingMouseInput::GetWheelY() const noexcept {
    return state_.wheelY;
}

bool InkingMouseInput::IsWheelScrolled() const noexcept {
    return state_.wheelX != 0.0f || state_.wheelY != 0.0f;
}

void InkingMouseInput::ResetFrameFlags() noexcept {
    state_.moved = false;
    state_.wheelX = 0.0f;
    state_.wheelY = 0.0f;
}
