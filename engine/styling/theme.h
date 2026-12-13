// engine/styling/theme.h — centralized styling: colors + metrics.
//
// Every widget reads its appearance from a Theme; nothing is hardcoded in
// the widget layer.  Built-in themes: "dark" (default) and "light".
#pragma once

#include <cmath>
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
    Color slider_grab;        // handle fill
    Color slider_grab_border;
    Color input_bg;
    Color input_border;
    Color input_text;
    Color caret;
    Color separator;
    Color progress_fill;

    // --- v2 styling: layered surfaces ---
    Color panel_bg_top;       // panel body gradient (top)
    Color button_top;         // button gradient (top)
    Color accent_top;         // accent fill gradient (top) — checkbox, slider fill
    Color title_accent;       // accent strip on panel title bars
    Color border_highlight;   // subtle inner top highlight on surfaces

    // --- v3 styling: cards, toggles, states, glow ---
    Color card_bg;            // card / section container body
    Color card_bg_top;
    Color card_border;
    Color toggle_track;       // pill switch, off
    Color toggle_track_on;
    Color toggle_knob;
    Color danger;             // destructive / error accent
    Color danger_top;
    Color danger_hover;
    Color success;
    Color warning;
    Color shadow_color;       // drop shadow tint (alpha scales with shadow_size)
    Color glow;               // active-element glow tint (slider grabs, toggles)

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
    // --- v3 metrics ---
    float card_rounding;      // card / container radius
    float grab_rounding;      // slider grab radius
    float toggle_width, toggle_height;
    float glow_size;          // radius of the active-element glow
    float frame_gradient;     // 0..1 vertical gradient amount on frames

    // --- animation ---
    float animation_speed;    // transition rate (1 / seconds)

    // --- typography ---
    float font_size;

    // --- v6: liquid glass / glassmorphism layer ---
    // `glass` is the master intensity (0 = flat rendering - VOID keeps 0 so
    // it matches the real app; every other theme layers glass on top).
    float glass = 0.0f;        // 0..1 master amount of glass layering
    float glass_alpha = 0.0f;  // frosted surface translucency (0..1)
    float glass_blur = 0.0f;   // backdrop blur radius in px (software rasterizer)
    float gloss = 0.0f;        // 0..1 specular highlight strength
    float glass_edge = 0.0f;   // 0..1 rim-light strength
    Color edge_light{};        // top rim / specular tint
    Color glass_tint{};        // surface tint blended over the frosted backdrop
};

const Theme& theme_dark();
const Theme& theme_light();
const Theme& theme_void();      // VOID-OPTIMIZER design language
const Theme& theme_dracula();
const Theme& theme_nord();
const Theme& theme_emerald();
const Theme& theme_ember();
const Theme& theme_violet();
const Theme& theme_aurora();  // liquid glass: deep indigo + cyan/violet glow
const Theme& theme_frost();   // liquid glass: bright frosted white-blue
const Theme& theme_by_name(const char* name); // falls back to dark

// ---------------------------------------------------------------- easing ---
// Curves for the animation system.  All take t in [0,1] and return [0,1]
// (ease_out_back briefly overshoots by design).
inline float ease_linear(float t) {
    return t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
}
inline float ease_out_cubic(float t) {
    t = ease_linear(t);
    const float u = 1.0f - t;
    return 1.0f - u * u * u;
}
inline float ease_in_out_cubic(float t) {
    t = ease_linear(t);
    return t < 0.5f ? 4.0f * t * t * t : 1.0f - std::pow(-2.0f * t + 2.0f, 3.0f) / 2.0f;
}
inline float ease_out_expo(float t) {
    t = ease_linear(t);
    return t >= 1.0f ? 1.0f : 1.0f - std::pow(2.0f, -10.0f * t);
}
// Subtle overshoot — for pop-ins and scale accents.
inline float ease_out_back(float t) {
    t = ease_linear(t);
    const float c1 = 1.70158f;
    const float c3 = c1 + 1.0f;
    const float u = t - 1.0f;
    return 1.0f + c3 * u * u * u + c1 * u * u;
}

} // namespace prism
