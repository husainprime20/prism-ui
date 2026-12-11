// engine/widgets/painter.cpp
#include "engine/widgets/painter.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace prism::ui {

void Painter::split_label(const char* label, const char** text_begin,
                          const char** text_end) {
    const char* begin = label ? label : "";
    const char* end = begin;
    while (*end && !(end[0] == '#' && end[1] == '#')) {
        ++end;
    }
    // Trim one trailing space from the visible part for "Button ##id".
    while (end > begin && end[-1] == ' ') {
        --end;
    }
    *text_begin = begin;
    *text_end = end;
}

void Painter::text(Vec2 pos, const char* text_begin, const char* text_end,
                   Color color) const {
    draw_.add_text(font_, pos, color, text_begin, text_end);
}

namespace {

Color mix(Color a, Color b, float t) {
    t = clamp(t, 0.0f, 1.0f);
    return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                 a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

float ease_smooth(float t) {
    t = clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

} // namespace

void Painter::elevated_panel(const Rect& rect, float rounding) const {
    // Soft drop shadow: concentric rounded rects with a slight downward bias.
    const Color& sh = theme_.shadow;
    for (int i = 4; i >= 1; --i) {
        Rect r = rect.expand(float(i) * 2.2f);
        r.y += float(i) * 0.9f;
        draw_.add_rect_filled(r, sh.with_alpha(sh.a * (0.085f * float(5 - i))),
                              rounding + float(i) * 2.2f);
    }
    // Layered surface: gradient body + outer border + inner top highlight.
    draw_.add_rect_filled_gradient(rect, theme_.panel_bg_top, theme_.panel_bg, rounding);
    draw_.add_rect(rect, theme_.border, rounding, 1.0f);
    draw_.add_rect(rect.expand(-1.0f), theme_.border_highlight,
                   std::max(0.0f, rounding - 1.0f), 1.0f);
}

void Painter::panel_background(const Rect& panel, const char* title, bool focused) const {
    elevated_panel(panel, theme_.window_rounding);

    const Color bg = focused ? theme_.title_bg_active : theme_.title_bg;
    const float th = theme_.title_bar_height;
    // Title bar fill clipped by the panel's rounded top.
    draw_.add_rect_filled_gradient(
        Rect{panel.x, panel.y, panel.width, th * 0.6f},
        mix(bg, Color{1, 1, 1, 0}, 0.045f), bg, theme_.window_rounding);
    draw_.add_rect_filled(
        Rect{panel.x, panel.y + th * 0.35f, panel.width, th * 0.65f}, bg,
        theme_.window_rounding * 0.4f);

    // Accent strip before the title.
    const float strip_h = th * 0.52f;
    draw_.add_rect_filled(
        Rect{panel.x + 7.0f, panel.y + (th - strip_h) * 0.5f, 3.0f, strip_h},
        theme_.title_accent, 1.5f);

    // Soft divider under the title bar.
    draw_.add_line({panel.x, panel.y + th}, {panel.x + panel.width, panel.y + th},
                   theme_.separator, 1.0f);

    if (title && *title) {
        const Vec2 ts = font_.measure(title);
        const Vec2 pos{panel.x + 18.0f, panel.y + (th - ts.y) * 0.5f};
        text(pos, title, nullptr, theme_.text);
    }
}

void Painter::button(const Rect& rect, const char* label, bool hovered, bool held,
                     float hover_t, float active_t) const {
    if (hover_t < 0.0f) {
        hover_t = hovered ? 1.0f : 0.0f;
    }
    if (active_t < 0.0f) {
        active_t = held ? 1.0f : 0.0f;
    }
    const float press = ease_smooth(active_t);

    // Layered fill: gradient body that lifts on hover, presses on hold.
    Color top = mix(theme_.button_top, mix(theme_.button_top, theme_.button_hovered, 0.85f),
                    hover_t);
    Color bottom = mix(theme_.button, theme_.button_hovered, hover_t * 0.8f);
    top = mix(top, theme_.button_active, press);
    bottom = mix(bottom, theme_.button_active, press);
    draw_.add_rect_filled_gradient(rect, top, bottom, theme_.frame_rounding);

    // Boundaries: outer border (accent on hover) + inner top highlight.
    const Color border = mix(mix(theme_.border, theme_.accent_hover, hover_t * 0.9f),
                             theme_.accent_active, press);
    draw_.add_rect(rect, border, theme_.frame_rounding, 1.0f);
    draw_.add_rect(rect.expand(-1.0f),
                   theme_.border_highlight.with_alpha(
                       theme_.border_highlight.a * (0.35f + 0.65f * hover_t)),
                   std::max(0.0f, theme_.frame_rounding - 1.0f), 1.0f);

    const char *b, *e;
    split_label(label, &b, &e);
    const Vec2 ts = font_.measure(b, e);
    Vec2 pos{rect.x + (rect.width - ts.x) * 0.5f,
             rect.y + (rect.height - ts.y) * 0.5f + press};
    text(pos, b, e, theme_.button_text);
}

void Painter::checkbox_box(const Rect& box, bool checked, bool hovered, bool held,
                           float check_t) const {
    if (check_t < 0.0f) {
        check_t = checked ? 1.0f : 0.0f;
    }
    const float t = ease_smooth(check_t);
    const float hover_t = hovered ? 1.0f : 0.0f;

    // Body: dark frame that fills with the accent gradient as it checks.
    const float rounding = std::min(6.0f, box.height * 0.28f);
    Color top = mix(mix(theme_.frame_bg, theme_.frame_bg_hovered, hover_t),
                    theme_.accent_top, t);
    Color bottom = mix(mix(theme_.frame_bg, theme_.frame_bg_active, held ? 1.0f : 0.0f),
                       theme_.accent, t);
    draw_.add_rect_filled_gradient(box, top, bottom, rounding);

    // Boundary: brightens toward accent while checked / hovered.
    const Color border = mix(mix(theme_.input_border, theme_.accent_hover, hover_t * 0.8f),
                             theme_.accent_active, t);
    draw_.add_rect(box, border, rounding, 1.0f);
    if (t < 1.0f) {
        draw_.add_rect(box.expand(-1.0f), theme_.border_highlight,
                       std::max(0.0f, rounding - 1.0f), 1.0f);
    }

    if (t > 0.01f) {
        // Check mark pops in: scaled about the box center.
        const float s_all = std::min(box.width, box.height) * (0.62f + 0.38f * t);
        const float cx = box.x + box.width * 0.5f;
        const float cy = box.y + box.height * 0.5f;
        const float x0 = cx - s_all * 0.5f, y0 = cy - s_all * 0.5f;
        const float s = s_all;
        const Color cm = theme_.check_mark.with_alpha(t);
        draw_.add_line({x0 + s * 0.24f, y0 + s * 0.52f}, {x0 + s * 0.43f, y0 + s * 0.71f},
                       cm, 2.1f);
        draw_.add_line({x0 + s * 0.43f, y0 + s * 0.71f}, {x0 + s * 0.77f, y0 + s * 0.30f},
                       cm, 2.1f);
    }
}

void Painter::slider_track(const Rect& track, float fraction, const char* value_text,
                           bool hovered, bool held, float hover_t, float active_t) const {
    if (hover_t < 0.0f) {
        hover_t = hovered ? 1.0f : 0.0f;
    }
    if (active_t < 0.0f) {
        active_t = held ? 1.0f : 0.0f;
    }
    const float act = ease_smooth(active_t);
    const float rounding = track.height * 0.5f;

    // Track: inset-looking rounded well with a hairline boundary.
    const Color well_top = mix(mix(theme_.slider_track, theme_.frame_bg_hovered, hover_t * 0.7f),
                               theme_.frame_bg_active, act * 0.6f);
    draw_.add_rect_filled_gradient(track, well_top, theme_.slider_track, rounding);
    draw_.add_rect(track, theme_.input_border, rounding, 1.0f);

    // Accent fill with a bright top edge.
    const float grab_w = std::max(theme_.grab_min_size, track.height * 0.55f);
    const float fill_w = std::max(grab_w * 0.5f, track.width * clamp(fraction, 0.0f, 1.0f));
    if (fill_w > 1.0f) {
        draw_.add_rect_filled_gradient(Rect{track.x, track.y, fill_w, track.height},
                                       theme_.accent_top, theme_.slider_fill, rounding);
    }

    // Grab handle: soft shadow ring + bright knob that grows on hover/press.
    const float cx = track.x + fill_w;
    const float cy = track.y + track.height * 0.5f;
    const float r = track.height * (0.40f + 0.10f * hover_t + 0.07f * act);
    draw_.add_circle_filled({cx, cy}, r + 1.6f,
                            theme_.shadow.with_alpha(theme_.shadow.a * 1.7f), 20);
    draw_.add_circle_filled({cx, cy}, r + 0.8f, theme_.slider_grab_border, 20);
    draw_.add_circle_filled({cx, cy}, r, theme_.slider_grab, 20);

    if (value_text && *value_text) {
        const Vec2 ts = font_.measure(value_text);
        const Color tc = fraction > 0.85f ? theme_.button_text : theme_.text_dim;
        text({track.x + track.width - ts.x - track.height * 0.45f,
              track.y + (track.height - ts.y) * 0.5f},
             value_text, nullptr, tc);
    }
}

void Painter::input_frame(const Rect& rect, const char* text_begin, const char* text_end,
                          size_t caret_byte, bool focused, float focus_t) const {
    if (focus_t < 0.0f) {
        focus_t = focused ? 1.0f : 0.0f;
    }
    draw_.add_rect_filled(rect, theme_.input_bg, theme_.frame_rounding);
    const Color border = mix(theme_.input_border, theme_.accent, ease_smooth(focus_t));
    draw_.add_rect(rect, border, theme_.frame_rounding,
                   theme_.frame_border_size + (1.5f - theme_.frame_border_size) * focus_t);
    draw_.add_rect(rect.expand(-1.0f), theme_.border_highlight,
                   std::max(0.0f, theme_.frame_rounding - 1.0f), 1.0f);
    const float pad = 8.0f;
    const Vec2 pos{rect.x + pad, rect.y + (rect.height - font_.line_height()) * 0.5f};
    if (text_begin && text_begin != text_end) {
        text(pos, text_begin, text_end, theme_.input_text);
    }
    if (focused) {
        const float caret_x =
            pos.x + font_.measure(text_begin, text_begin + caret_byte).x;
        draw_.add_line({caret_x, rect.y + 6.0f}, {caret_x, rect.y + rect.height - 6.0f},
                       theme_.caret, 1.5f);
    }
}

void Painter::progress_bar(const Rect& rect, float fraction, const char* overlay) const {
    const float rounding = rect.height * 0.5f;
    draw_.add_rect_filled(rect, theme_.frame_bg, rounding);
    draw_.add_rect(rect, theme_.input_border, rounding, 1.0f);
    const float w = rect.width * clamp(fraction, 0.0f, 1.0f);
    if (w > 0.5f) {
        draw_.add_rect_filled_gradient(Rect{rect.x, rect.y, w, rect.height},
                                       theme_.accent_top, theme_.progress_fill, rounding);
    }
    if (overlay && *overlay) {
        const Vec2 ts = font_.measure(overlay);
        text({rect.x + (rect.width - ts.x) * 0.5f,
              rect.y + (rect.height - ts.y) * 0.5f},
             overlay, nullptr, theme_.text);
    }
}

void Painter::separator(const Rect& rect) const {
    const float y = rect.y + rect.height * 0.5f;
    draw_.add_line({rect.x, y}, {rect.x + rect.width, y},
                   theme_.separator, theme_.separator_thickness);
    // Short accent-tinted segment at the left edge for style.
    draw_.add_line({rect.x, y},
                   {rect.x + std::min(rect.width * 0.18f, 56.0f), y},
                   theme_.border_highlight.with_alpha(theme_.border_highlight.a * 1.6f),
                   theme_.separator_thickness);
}
} // namespace prism::ui
