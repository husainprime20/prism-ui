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

void Painter::elevated_panel(const Rect& rect, float rounding) const {
    // Cheap soft shadow: a few concentric expanded rounded rects.
    const Color& sh = theme_.shadow;
    for (int i = 3; i >= 1; --i) {
        draw_.add_rect_filled(rect.expand(float(i) * 2.0f),
                              sh.with_alpha(sh.a * (0.10f * float(4 - i))),
                              rounding + float(i) * 2.0f);
    }
    draw_.add_rect_filled(rect, theme_.panel_bg, rounding);
    draw_.add_rect(rect, theme_.border, rounding, 1.0f);
}

void Painter::panel_background(const Rect& panel, const char* title, bool focused) const {
    elevated_panel(panel, theme_.window_rounding);

    const Rect title_rect{panel.x, panel.y, panel.width, theme_.title_bar_height};
    const Color& bg = focused ? theme_.title_bg_active : theme_.title_bg;
    // Title bar fill clipped by the panel's rounded top: draw slightly inset
    // rounded rect then the exact rect over the lower part of the bar.
    draw_.add_rect_filled(Rect{panel.x, panel.y, panel.width, theme_.title_bar_height * 0.6f},
                          bg, theme_.window_rounding);
    draw_.add_rect_filled(
        Rect{panel.x, panel.y + theme_.title_bar_height * 0.35f, panel.width,
             theme_.title_bar_height * 0.65f},
        bg, theme_.window_rounding * 0.4f);
    // Bottom edge of the title bar.
    draw_.add_line({panel.x, panel.y + theme_.title_bar_height},
                   {panel.x + panel.width, panel.y + theme_.title_bar_height},
                   theme_.border, 1.0f);

    if (title && *title) {
        const Vec2 ts = font_.measure(title);
        const Vec2 pos{panel.x + theme_.window_padding_x,
                       panel.y + (theme_.title_bar_height - ts.y) * 0.5f};
        text(pos, title, nullptr, theme_.text);
    }
    (void)title_rect;
}

void Painter::button(const Rect& rect, const char* label, bool hovered, bool held) const {
    Color bg = theme_.button;
    if (held) {
        bg = theme_.button_active;
    } else if (hovered) {
        bg = theme_.button_hovered;
    }
    draw_.add_rect_filled(rect, bg, theme_.frame_rounding);
    if (hovered || held) {
        draw_.add_rect(rect, held ? theme_.accent_active : theme_.accent_hover,
                       theme_.frame_rounding, 1.0f);
    } else {
        draw_.add_rect(rect, theme_.border, theme_.frame_rounding, 1.0f);
    }
    const char *b, *e;
    split_label(label, &b, &e);
    const Vec2 ts = font_.measure(b, e);
    text({rect.x + (rect.width - ts.x) * 0.5f, rect.y + (rect.height - ts.y) * 0.5f}, b, e,
         theme_.button_text);
}

void Painter::checkbox_box(const Rect& box, bool checked, bool hovered, bool held) const {
    Color bg = theme_.frame_bg;
    if (hovered) {
        bg = theme_.frame_bg_hovered;
    }
    if (held) {
        bg = theme_.frame_bg_active;
    }
    if (checked) {
        bg = hovered ? theme_.accent_hover : theme_.accent;
    }
    draw_.add_rect_filled(box, bg, 5.0f);
    draw_.add_rect(box, checked ? Color{0, 0, 0, 0} : theme_.input_border, 5.0f, 1.0f);
    if (checked) {
        // Check mark from two strokes.
        const float x0 = box.x, y0 = box.y, s = std::min(box.width, box.height);
        draw_.add_line({x0 + s * 0.26f, y0 + s * 0.52f}, {x0 + s * 0.44f, y0 + s * 0.70f},
                       theme_.check_mark.with_alpha(1.0f), 2.2f);
        draw_.add_line({x0 + s * 0.44f, y0 + s * 0.70f}, {x0 + s * 0.76f, y0 + s * 0.32f},
                       theme_.check_mark.with_alpha(1.0f), 2.2f);
    }
}

void Painter::slider_track(const Rect& track, float fraction, const char* value_text,
                           bool hovered, bool held) const {
    const float rounding = track.height * 0.5f;
    draw_.add_rect_filled(track, hovered ? theme_.frame_bg_hovered : theme_.slider_track,
                          rounding);
    const float grab_w = std::max(theme_.grab_min_size, track.height * 0.55f);
    const float fill_w = std::max(grab_w * 0.5f, track.width * fraction);
    draw_.add_rect_filled(Rect{track.x, track.y, fill_w, track.height},
                          theme_.slider_fill, rounding);
    // Grab pill.
    const float gx = track.x + (track.width - grab_w) * fraction;
    const Rect grab{gx, track.y, grab_w, track.height};
    draw_.add_rect_filled(grab, held ? theme_.accent_active : Color::rgba8(255, 255, 255, 235),
                          rounding);
    if (value_text && *value_text) {
        const Vec2 ts = font_.measure(value_text);
        Color tc = theme_.text;
        if (fraction > 0.85f) {
            tc = theme_.button_text;
        }
        text({track.x + track.width - ts.x - track.height * 0.45f,
              track.y + (track.height - ts.y) * 0.5f},
             value_text, nullptr, tc);
    }
}

void Painter::input_frame(const Rect& rect, const char* text_begin, const char* text_end,
                          size_t caret_byte, bool focused) const {
    draw_.add_rect_filled(rect, theme_.input_bg, theme_.frame_rounding);
    draw_.add_rect(rect, focused ? theme_.accent : theme_.input_border, theme_.frame_rounding,
                   focused ? 1.4f : theme_.frame_border_size);
    const float pad = 8.0f;
    const Vec2 pos{rect.x + pad, rect.y + (rect.height - font_.line_height()) * 0.5f};
    if (text_begin && text_begin != text_end) {
        text(pos, text_begin, text_end, theme_.input_text);
    }
    if (focused) {
        // Caret after the byte offset.
        const float caret_x =
            pos.x + font_.measure(text_begin, text_begin + caret_byte).x;
        draw_.add_line({caret_x, rect.y + 6.0f}, {caret_x, rect.y + rect.height - 6.0f},
                       theme_.caret, 1.5f);
    }
}

void Painter::progress_bar(const Rect& rect, float fraction, const char* overlay) const {
    const float rounding = rect.height * 0.5f;
    draw_.add_rect_filled(rect, theme_.frame_bg, rounding);
    const float w = rect.width * clamp(fraction, 0.0f, 1.0f);
    if (w > 0.5f) {
        draw_.add_rect_filled(Rect{rect.x, rect.y, w, rect.height}, theme_.progress_fill,
                              rounding);
    }
    if (overlay && *overlay) {
        const Vec2 ts = font_.measure(overlay);
        text({rect.x + (rect.width - ts.x) * 0.5f,
              rect.y + (rect.height - ts.y) * 0.5f},
             overlay, nullptr, theme_.text);
    }
}

void Painter::separator(const Rect& rect) const {
    draw_.add_line({rect.x, rect.y + rect.height * 0.5f},
                   {rect.x + rect.width, rect.y + rect.height * 0.5f},
                   theme_.separator, theme_.separator_thickness);
}

} // namespace prism::ui
