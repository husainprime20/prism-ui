// engine/events/input.cpp
#include "engine/events/input.h"

#include <cstring>

namespace prism {

void InputState::begin_frame() {
    scroll_ = {};
    text_.clear();
    resized_ = false;
    for (bool& b : mouse_clicked_) b = false;
    for (bool& b : mouse_released_) b = false;
    for (bool& b : key_pressed_) b = false;
}

bool InputState::apply_event(const prism_event& event) {
    switch (event.type) {
    case PRISM_EVENT_MOUSE_MOVE:
        mouse_pos_ = {event.data.mouse_move.x, event.data.mouse_move.y};
        return true;
    case PRISM_EVENT_MOUSE_BUTTON: {
        const int b = event.data.mouse_button.button;
        if (b < 0 || b >= PRISM_MOUSE_BUTTON_COUNT) {
            return false;
        }
        mouse_pos_ = {event.data.mouse_button.x, event.data.mouse_button.y};
        const bool pressed = event.data.mouse_button.pressed != 0;
        if (pressed && !mouse_down_[b]) {
            mouse_clicked_[b] = true;
        } else if (!pressed && mouse_down_[b]) {
            mouse_released_[b] = true;
        }
        mouse_down_[b] = pressed;
        return true;
    }
    case PRISM_EVENT_MOUSE_SCROLL:
        scroll_ = {event.data.mouse_scroll.dx, event.data.mouse_scroll.dy};
        return true;
    case PRISM_EVENT_KEY: {
        const int k = event.data.key.key;
        if (k <= PRISM_KEY_NONE || k >= kKeyCount) {
            return false;
        }
        const bool pressed = event.data.key.pressed != 0;
        if (pressed && !key_down_[k]) {
            key_pressed_[k] = true;
        }
        key_down_[k] = pressed;
        key_mods_ = event.flags;
        return true;
    }
    case PRISM_EVENT_TEXT: {
        const char* s = event.data.text.utf8;
        char buf[PRISM_EVENT_TEXT_MAX + 1];
        std::memcpy(buf, s, PRISM_EVENT_TEXT_MAX);
        buf[PRISM_EVENT_TEXT_MAX] = '\0';
        text_ += buf;
        return true;
    }
    case PRISM_EVENT_WINDOW_RESIZE:
        window_size_ = {event.data.resize.width, event.data.resize.height};
        resized_ = true;
        return true;
    case PRISM_EVENT_WINDOW_CLOSE:
        return true;
    default:
        return false;
    }
}

} // namespace prism
