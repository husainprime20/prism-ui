// engine/styling/theme.h — centralized styling: colors + metrics.
//
// Every widget reads its appearance from a Theme; nothing is hardcoded in
// the widget layer.  Built-in themes: "dark" (default) and "light".
#pragma once

#include <cstdint>

#include "engine/core/types.h"

namespace prism {

struct Theme {
    // --- palette (straight alpha RGBA) ---
    Color window_bg;      // application background
    Color panel_bg;       // floating panel / window body
    Color title_bg;       // unfocused title bar
    Color title_bg_active;
    Color border;
    Color shadow;
    Color text;
    Color text_dim;
    Color text_disabled;
    Color accent;
    Color accent_hover;
    Color accent_active;
    Color button;
    Color button_hovered;
    Color button_active;
    Color button_text;
    Color frame_bg;       // input / slider / checkbox body
    Color frame_bg_hovered;
    Color frame_bg_active;
    Color check_mark;
    Color slider_track;
    Color slider_fill;
    Color input_bg;
    Color input_border;
    Color input_text;
    Color caret;
    Color separator;
    Color progress_fill;

    // --- metrics (logical pixels) ---
    float window_rounding;
    float window_padding_x, window_padding_y;
    float title_bar_height;
    float item_spacing_x, item_spacing_y;
    float item_height;        // default widget height (buttons, inputs)
    float frame_rounding;     // input/button corner radius
    float frame_border_size;
    float separator_thickness;
    float indent_spacing;
    float grab_min_size;      // slider grab minimum width
    float shadow_size;

    // --- typography ---
    float font_size;
};

const Theme& theme_dark();
const Theme& theme_light();
const Theme& theme_by_name(const char* name); // falls back to dark

} // namespace prism
