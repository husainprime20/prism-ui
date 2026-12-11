// engine/events/input.h — per-frame input state derived from prism_events.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "engine/core/types.h"
#include "include/prismgui/prismgui.h"

namespace prism {

// Snapshot of input for the frame being built.  Owned by the UI context.
class InputState {
public:
    // Clears per-frame deltas (keep held state and position).
    void begin_frame();
    // Applies one event; returns false if the event type is unknown.
    bool apply_event(const prism_event& event);

    Vec2 mouse_pos() const { return mouse_pos_; }
    Vec2 scroll_delta() const { return scroll_; }
    // UTF-8 text entered during this frame.
    const std::string& text_input() const { return text_; }

    bool mouse_down(int button) const {
        return button >= 0 && button < PRISM_MOUSE_BUTTON_COUNT && mouse_down_[button];
    }
    bool mouse_clicked(int button) const {
        return button >= 0 && button < PRISM_MOUSE_BUTTON_COUNT && mouse_clicked_[button];
    }
    bool mouse_released(int button) const {
        return button >= 0 && button < PRISM_MOUSE_BUTTON_COUNT && mouse_released_[button];
    }
    bool key_down(prism_key key) const { return key_down_[int(key)]; }
    bool key_pressed(prism_key key) const { return key_pressed_[int(key)]; }
    uint32_t key_mods() const { return key_mods_; }

    bool window_resized() const { return resized_; }
    Vec2 window_size() const { return window_size_; }

private:
    static constexpr int kKeyCount = 16;

    Vec2 mouse_pos_{};
    Vec2 scroll_{};
    Vec2 window_size_{};
    std::string text_;
    bool mouse_down_[PRISM_MOUSE_BUTTON_COUNT] = {};
    bool mouse_clicked_[PRISM_MOUSE_BUTTON_COUNT] = {};
    bool mouse_released_[PRISM_MOUSE_BUTTON_COUNT] = {};
    bool key_down_[kKeyCount] = {};
    bool key_pressed_[kKeyCount] = {};
    uint32_t key_mods_ = 0;
    bool resized_ = false;
};

} // namespace prism
