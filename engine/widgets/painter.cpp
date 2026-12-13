// engine/widgets/painter.cpp
#include "engine/widgets/painter.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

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

void Painter::soft_shadow(const Rect& rect, float rounding) const {
    // Exactly the historical shadow (VOID keeps its flat look byte-for-byte).
    const Color& sh = theme_.shadow;
    for (int i = 4; i >= 1; --i) {
        Rect r = rect.expand(float(i) * 2.2f);
        r.y += float(i) * 0.9f;
        draw_.add_rect_filled(r, sh.with_alpha(sh.a * (0.085f * float(5 - i))),
                              rounding + float(i) * 2.2f);
    }
}

void Painter::gloss_top(const Rect& rect, float rounding, float strength) const {
    if (strength <= 0.01f || rect.height < 6.0f) {
        return;
    }
    // Specular band across the top half, fading downward.
    const float gh = rect.height * 0.52f;
    draw_.add_rect_filled_gradient(
        Rect{rect.x + 1.0f, rect.y + 1.0f, rect.width - 2.0f, gh},
        Color{1.0f, 1.0f, 1.0f, 0.16f * strength},
        Color{1.0f, 1.0f, 1.0f, 0.0f},
        std::max(0.0f, rounding - 1.0f));
}

void Painter::inner_shade(const Rect& rect, float rounding, float strength) const {
    if (strength <= 0.01f || rect.height < 6.0f) {
        return;
    }
    // Inset depth: shadow falls in from the top, light pools along the bottom.
    const float th = std::min(rect.height * 0.32f, 7.0f);
    const Color& sh = theme_.shadow;
    draw_.add_rect_filled_gradient(
        Rect{rect.x + 1.0f, rect.y + 1.0f, rect.width - 2.0f, th},
        sh.with_alpha(sh.a * 0.55f * strength), sh.with_alpha(0.0f),
        std::max(0.0f, rounding - 1.0f));
    const float bh = std::min(rect.height * 0.26f, 5.0f);
    const Color& el = theme_.edge_light;
    draw_.add_rect_filled_gradient(
        Rect{rect.x + 1.0f, rect.y + rect.height - bh - 1.0f, rect.width - 2.0f, bh},
        el.with_alpha(0.0f), el.with_alpha(el.a * 0.30f * strength),
        std::max(0.0f, rounding - 1.0f));
}

void Painter::rim_light(const Rect& rect, float rounding) const {
    const float G = theme_.glass;
    draw_.add_rect(rect, theme_.border, rounding, 1.0f);
    draw_.add_rect(rect.expand(-1.0f), theme_.border_highlight,
                   std::max(0.0f, rounding - 1.0f), 1.0f);
    if (G > 0.01f && theme_.glass_edge > 0.01f) {
        // Liquid-glass top rim: a bright specular edge line.
        const float inset = rounding > 2.0f ? 2.0f : 1.0f;
        const float y = rect.y + inset;
        const Color rim = theme_.edge_light.with_alpha(
            theme_.edge_light.a * theme_.glass_edge * G);
        draw_.add_line({rect.x + rounding + 1.0f, y},
                       {rect.x + rect.width - rounding - 1.0f, y}, rim, 1.6f);
        // Faint reflected rim along the bottom edge.
        const float yb = rect.y + rect.height - inset;
        draw_.add_line({rect.x + rounding + 1.0f, yb},
                       {rect.x + rect.width - rounding - 1.0f, yb},
                       rim.with_alpha(rim.a * 0.5f), 1.0f);
    }
}

void Painter::glass_surface(const Rect& rect, float rounding, Color top,
                            Color bottom) const {
    const float G = theme_.glass;
    soft_shadow(rect, rounding);
    if (G > 0.01f) {
        // Contact shadow: tight dark halo hugging the panel base for depth.
        const Color& sh = theme_.shadow;
        draw_.add_rect_filled(
            Rect{rect.x - 1.6f, rect.y - 0.2f, rect.width + 3.2f, rect.height + 3.2f},
            sh.with_alpha(sh.a * 0.28f), rounding + 1.6f);
    }
    if (G > 0.01f && theme_.glass_blur > 0.01f) {
        // Frost the backdrop, then lay the translucent tint over it.
        draw_.add_glass_panel(rect, theme_.glass_tint, rounding,
                              theme_.glass_blur * G);
        top = top.with_alpha(top.a * (1.0f - 0.5f * theme_.glass_alpha * G));
        bottom = bottom.with_alpha(
            bottom.a * (1.0f - 0.5f * theme_.glass_alpha * G));
    }
    draw_.add_rect_filled_gradient(rect, top, bottom, rounding);
    if (G > 0.01f) {
        inner_shade(rect, rounding, 0.5f * G);
        gloss_top(rect, rounding, theme_.gloss * G * 0.7f);
    }
    rim_light(rect, rounding);
}

void Painter::elevated_panel(const Rect& rect, float rounding) const {
    glass_surface(rect, rounding, theme_.panel_bg_top, theme_.panel_bg);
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

    // Liquid glass: soft accent glow behind the button on hover.
    if (theme_.glass > 0.01f && hover_t > 0.01f) {
        draw_.add_rect_filled(rect.expand(3.0f),
                              theme_.glow.with_alpha(theme_.glow.a * 0.5f *
                                                     ease_smooth(hover_t)),
                              theme_.frame_rounding + 3.0f);
    }
    // Layered fill: gradient body that lifts on hover, presses on hold.
    Color top = mix(theme_.button_top, mix(theme_.button_top, theme_.button_hovered, 0.85f),
                    hover_t);
    Color bottom = mix(theme_.button, theme_.button_hovered, hover_t * 0.8f);
    top = mix(top, theme_.button_active, press);
    bottom = mix(bottom, theme_.button_active, press);
    draw_.add_rect_filled_gradient(rect, top, bottom, theme_.frame_rounding);
    if (theme_.glass > 0.01f) {
        inner_shade(rect, theme_.frame_rounding, 0.40f * theme_.glass * (1.0f - press * 0.6f));
        gloss_top(rect, theme_.frame_rounding,
                  theme_.gloss * theme_.glass * (1.0f - press * 0.5f));
        // Specular hairline along the top edge.
        const float rr = theme_.frame_rounding;
        const Color sp = theme_.edge_light.with_alpha(
            theme_.edge_light.a * (0.55f + 0.45f * hover_t) * theme_.gloss);
        draw_.add_line({rect.x + rr + 1.0f, rect.y + 1.5f},
                       {rect.x + rect.width - rr - 1.0f, rect.y + 1.5f}, sp, 1.2f);
    }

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
    if (theme_.glass > 0.01f && t > 0.01f) {
        draw_.add_rect_filled(box.expand(2.5f),
                              theme_.glow.with_alpha(theme_.glow.a * 0.6f * t),
                              rounding + 2.5f);
    }
    draw_.add_rect_filled_gradient(box, top, bottom, rounding);
    if (theme_.glass > 0.01f) {
        inner_shade(box, rounding, 0.45f * theme_.glass * (1.0f - t * 0.7f));
        gloss_top(box, rounding, theme_.gloss * theme_.glass * 0.6f);
    }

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
    if (theme_.glass > 0.01f) {
        inner_shade(track, rounding, 0.55f * theme_.glass);
    }
    draw_.add_rect(track, theme_.input_border, rounding, 1.0f);

    // Accent fill with a bright top edge.
    const float grab_w = std::max(theme_.grab_min_size, track.height * 0.55f);
    const float fill_w = std::max(grab_w * 0.5f, track.width * clamp(fraction, 0.0f, 1.0f));
    if (fill_w > 1.0f) {
        draw_.add_rect_filled_gradient(Rect{track.x, track.y, fill_w, track.height},
                                       theme_.accent_top, theme_.slider_fill, rounding);
        if (theme_.glass > 0.01f) {
            // Bright energy hairline riding the top of the fill.
            draw_.add_line({track.x + rounding, track.y + 1.5f},
                           {track.x + fill_w - rounding * 0.6f, track.y + 1.5f},
                           theme_.edge_light.with_alpha(
                               theme_.edge_light.a * theme_.gloss * 0.55f), 1.2f);
        }
    }

    // Grab handle: soft shadow ring + bright knob that grows on hover/press.
    const float cx = track.x + fill_w;
    const float cy = track.y + track.height * 0.5f;
    const float r = track.height * (0.40f + 0.10f * hover_t + 0.07f * act);
    if (theme_.glass > 0.01f) {
        const float g = ease_smooth(hover_t * 0.6f + act * 0.8f);
        draw_.add_circle_filled({cx, cy}, r + 3.5f + 2.0f * g,
                                theme_.glow.with_alpha(theme_.glow.a * (0.35f + 0.55f * g)),
                                20);
    }
    draw_.add_circle_filled({cx, cy}, r + 1.6f,
                            theme_.shadow.with_alpha(theme_.shadow.a * 1.7f), 20);
    draw_.add_circle_filled({cx, cy}, r + 0.8f, theme_.slider_grab_border, 20);
    draw_.add_circle_filled({cx, cy}, r, theme_.slider_grab, 20);
    if (theme_.glass > 0.01f) {
        // Chrome knob: broad soft highlight, hot specular dot, bottom bounce.
        draw_.add_circle_filled({cx - r * 0.28f, cy - r * 0.32f}, r * 0.58f,
                                theme_.edge_light.with_alpha(
                                    theme_.edge_light.a * theme_.gloss * 0.45f), 18);
        draw_.add_circle_filled({cx - r * 0.30f, cy - r * 0.40f}, r * 0.22f,
                                Color{1.0f, 1.0f, 1.0f, 0.80f * theme_.gloss}, 12);
        draw_.add_circle_filled({cx + r * 0.10f, cy + r * 0.52f}, r * 0.34f,
                                theme_.edge_light.with_alpha(
                                    theme_.edge_light.a * theme_.gloss * 0.28f), 12);
    }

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
    if (theme_.glass > 0.01f && focus_t > 0.01f) {
        draw_.add_rect_filled(rect.expand(2.5f),
                              theme_.glow.with_alpha(theme_.glow.a * 0.5f *
                                                     ease_smooth(focus_t)),
                              theme_.frame_rounding + 2.5f);
    }
    draw_.add_rect_filled(rect, theme_.input_bg, theme_.frame_rounding);
    if (theme_.glass > 0.01f) {
        inner_shade(rect, theme_.frame_rounding, 0.45f * theme_.glass);
        gloss_top(rect, theme_.frame_rounding,
                  theme_.gloss * theme_.glass * 0.5f);
    }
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
    if (theme_.glass > 0.01f) {
        inner_shade(rect, rounding, 0.5f * theme_.glass);
    }
    draw_.add_rect(rect, theme_.input_border, rounding, 1.0f);
    const float w = rect.width * clamp(fraction, 0.0f, 1.0f);
    if (w > 0.5f) {
        draw_.add_rect_filled_gradient(Rect{rect.x, rect.y, w, rect.height},
                                       theme_.accent_top, theme_.progress_fill, rounding);
        if (theme_.glass > 0.01f) {
            gloss_top(Rect{rect.x, rect.y, w, rect.height}, rounding,
                      theme_.gloss * theme_.glass);
            // Luminous leading edge: halo + hot core.
            draw_.add_circle_filled({rect.x + w, rect.y + rect.height * 0.5f},
                                    rect.height * 0.42f,
                                    theme_.glow.with_alpha(theme_.glow.a * 0.75f),
                                    16);
            draw_.add_circle_filled({rect.x + w, rect.y + rect.height * 0.5f},
                                    rect.height * 0.16f,
                                    Color{1.0f, 1.0f, 1.0f, 0.85f * theme_.gloss}, 12);
        }
    }
    if (overlay && *overlay) {
        const Vec2 ts = font_.measure(overlay);
        text({rect.x + (rect.width - ts.x) * 0.5f,
              rect.y + (rect.height - ts.y) * 0.5f},
             overlay, nullptr, theme_.text);
    }
}

void Painter::chevron(Vec2 center, float size, bool down, Color color) const {
    const float s = size * 0.5f;
    if (down) {
        draw_.add_triangle_filled({center.x - s, center.y - s * 0.45f},
                                  {center.x + s, center.y - s * 0.45f},
                                  {center.x, center.y + s * 0.6f}, color);
    } else {
        draw_.add_triangle_filled({center.x - s, center.y + s * 0.45f},
                                  {center.x + s, center.y + s * 0.45f},
                                  {center.x, center.y - s * 0.6f}, color);
    }
}

void Painter::ring_gauge(const Rect& rect, float fraction, const char* caption,
                         const char* value_text) const {
    const float f = clamp(fraction, 0.0f, 1.0f);
    const Vec2 center{rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};
    const float radius = std::min(rect.width, rect.height) * 0.5f - 3.0f;
    // Track + value arc (12 o'clock, clockwise).
    draw_.add_circle(center, radius, theme_.slider_track, 48, 3.0f);
    if (f > 0.002f) {
        if (theme_.glass > 0.01f) {
            draw_.add_arc(center, radius, 0.0f, f * 6.2831853f,
                          theme_.glow.with_alpha(theme_.glow.a * 0.9f), 48, 6.0f);
        }
        draw_.add_arc(center, radius, 0.0f, f * 6.2831853f, theme_.accent, 48, 3.0f);
    }
    if (caption && *caption) {
        const Vec2 sz = font_.measure(caption);
        draw_.add_text(font_, {center.x - sz.x * 0.5f, center.y - sz.y * 0.5f},
                       theme_.text, caption);
    }
    if (value_text && *value_text) {
        const Vec2 sz = font_.measure(value_text);
        draw_.add_text(font_, {center.x - sz.x * 0.5f, rect.y + rect.height},
                       theme_.text_dim, value_text);
    }
}

void Painter::sparkline(const Rect& rect, const float* values, int count,
                        float max_value, Color color, Color fill) const {
    if (!values || count < 2 || rect.width < 2.0f || rect.height < 2.0f) {
        return;
    }
    const float max_v = max_value > 0.0f ? max_value : 1.0f;
    const float dx = rect.width / float(count - 1);
    std::vector<Vec2> pts(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const float t = clamp(values[i] / max_v, 0.0f, 1.0f);
        pts[size_t(i)] = {rect.x + dx * float(i), rect.y + rect.height * (1.0f - t)};
    }
    // Soft fill under the line.
    if (fill.a > 0.0f) {
        std::vector<Vec2> poly(static_cast<size_t>(count) + 2);
        std::copy(pts.begin(), pts.end(), poly.begin());
        poly[size_t(count)] = {rect.x + rect.width, rect.y + rect.height};
        poly[size_t(count) + 1] = {rect.x, rect.y + rect.height};
        draw_.add_convex_poly(poly.data(), poly.size(), fill);
    }
    for (int i = 0; i + 1 < count; ++i) {
        draw_.add_line(pts[size_t(i)], pts[size_t(i) + 1], color, 1.5f);
    }
}

void Painter::metric_card(const Rect& rect, const char* label, const char* value,
                          const char* unit, float hover_t) const {
    const float hov = ease_smooth(hover_t);
    const Color top = mix(theme_.panel_bg_top, theme_.button_top, hov * 0.6f);
    if (theme_.glass > 0.01f) {
        glass_surface(rect, theme_.window_rounding, top, theme_.panel_bg);
        draw_.add_rect(rect, mix(theme_.border, theme_.border_highlight, hov),
                       theme_.window_rounding);
    } else {
        draw_.add_rect_filled_gradient(rect, top, theme_.panel_bg, theme_.window_rounding);
        draw_.add_rect(rect, mix(theme_.border, theme_.border_highlight, hov),
                       theme_.window_rounding);
    }
    // Label: tracked small caps.
    if (label && *label) {
        draw_.add_text(font_, {rect.x + 12.0f, rect.y + 10.0f}, theme_.text_dim, label,
                       nullptr, 1.1f);
    }
    if (value && *value) {
        draw_.add_text(font_, {rect.x + 12.0f, rect.y + rect.height - 30.0f}, theme_.text,
                       value);
    }
    if (unit && *unit) {
        const float vx = rect.x + 12.0f + font_.measure(value).x + 6.0f;
        draw_.add_text(font_, {vx, rect.y + rect.height - 26.0f}, theme_.text_dim, unit);
    }
}

void Painter::scrollbar(const Rect& track, float thumb01, float thumb_size01,
                        float hover_t) const {
    const float hov = ease_smooth(hover_t);
    draw_.add_rect_filled(track, theme_.frame_bg, track.width * 0.5f);
    const float h = std::max(24.0f, track.height * clamp(thumb_size01, 0.05f, 1.0f));
    const float travel = track.height - h;
    const float y = track.y + travel * clamp(thumb01, 0.0f, 1.0f);
    const Rect thumb{track.x, y, track.width, h};
    if (theme_.glass > 0.01f) {
        inner_shade(track, track.width * 0.5f, 0.5f * theme_.glass);
    }
    draw_.add_rect_filled(thumb, mix(theme_.slider_grab, theme_.accent, hov * 0.5f),
                          thumb.width * 0.5f);
    if (theme_.glass > 0.01f) {
        gloss_top(thumb, thumb.width * 0.5f, theme_.gloss * theme_.glass * 0.5f);
        draw_.add_line({thumb.x + 3.0f, thumb.y + 4.0f},
                       {thumb.x + thumb.width - 3.0f, thumb.y + 4.0f},
                       theme_.edge_light.with_alpha(
                           theme_.edge_light.a * theme_.gloss * 0.6f), 1.2f);
    }
}

void Painter::tab_button(const Rect& rect, const char* label, bool active, float hover_t,
                         float active_t) const {
    const float hov = ease_smooth(hover_t);
    const float act = ease_smooth(active_t);
    if (act > 0.002f || hov > 0.002f) {
        const Color base = mix(Color{theme_.button.r, theme_.button.g,
                                     theme_.button.b, 0.0f},
                               theme_.frame_bg_hovered, hov * 0.8f + act * 0.5f);
        if (theme_.glass > 0.01f) {
            if (act > 0.01f) {
                draw_.add_rect_filled(rect.expand(2.5f),
                                      theme_.glow.with_alpha(theme_.glow.a * 0.35f * act),
                                      theme_.frame_rounding + 2.5f);
            }
            draw_.add_rect_filled_gradient(rect, mix(base, theme_.button_top, act * 0.7f),
                                           base, theme_.frame_rounding);
            inner_shade(rect, theme_.frame_rounding,
                        0.35f * theme_.glass * (1.0f - act * 0.6f));
            gloss_top(rect, theme_.frame_rounding,
                      theme_.gloss * theme_.glass * (0.35f + 0.65f * act));
            const Color sp = theme_.edge_light.with_alpha(
                theme_.edge_light.a * theme_.gloss * (0.3f + 0.7f * act));
            draw_.add_line({rect.x + theme_.frame_rounding + 1.0f, rect.y + 1.5f},
                           {rect.x + rect.width - theme_.frame_rounding - 1.0f,
                            rect.y + 1.5f}, sp, 1.2f);
        } else {
            draw_.add_rect_filled(rect, base, theme_.frame_rounding);
        }
    }
    const Vec2 sz = font_.measure(label);
    const Vec2 pos{rect.x + (rect.width - sz.x) * 0.5f,
                   rect.y + (rect.height - sz.y) * 0.5f};
    const Color text = mix(theme_.text, theme_.text, act); // act keeps text full
    draw_.add_text(font_, pos, active || hov > 0.5f ? theme_.text : theme_.text_dim,
                   label);
    (void)text;
}

void Painter::tab_indicator(const Rect& rect, float /*t*/) const {
    draw_.add_rect_filled_gradient(rect, theme_.accent_top, theme_.accent,
                                   rect.height * 0.5f);
}

void Painter::toast_card(const Rect& rect, int kind, const char* message,
                         float alpha) const {
    Color stripe = theme_.accent;
    if (kind == 1) {
        stripe = Color{0.30f, 0.78f, 0.42f, 1.0f};
    } else if (kind == 2) {
        stripe = Color{0.92f, 0.66f, 0.22f, 1.0f};
    } else if (kind == 3) {
        stripe = Color{0.88f, 0.32f, 0.35f, 1.0f};
    }
    stripe.a = alpha;
    Color bg = theme_.panel_bg;
    bg.a = alpha;
    Color bd = theme_.border;
    bd.a = alpha;
    if (theme_.glass > 0.01f && theme_.glass_blur > 0.01f) {
        draw_.add_glass_panel(rect, theme_.glass_tint.with_alpha(
                                theme_.glass_tint.a * alpha), theme_.window_rounding,
                              theme_.glass_blur * theme_.glass);
    }
    draw_.add_rect_filled_gradient(rect, bg, theme_.panel_bg_top, theme_.window_rounding);
    if (theme_.glass > 0.01f) {
        gloss_top(rect, theme_.window_rounding, theme_.gloss * theme_.glass * 0.7f);
    }
    draw_.add_rect(rect, bd, theme_.window_rounding);
    const Rect strip{rect.x, rect.y + 6.0f, 3.0f, rect.height - 12.0f};
    draw_.add_rect_filled(strip, stripe, 1.5f);
    if (message) {
        Color txt = theme_.text;
        txt.a = alpha;
        draw_.add_text(font_, {rect.x + 14.0f, rect.y + (rect.height - font_.line_height()) * 0.5f},
                       txt, message);
    }
}

void Painter::popup_frame(const Rect& rect, float open_t) const {
    const float t = ease_out_back(clamp(open_t, 0.0f, 1.0f));
    (void)t;
    // Layered elevation: shadow + gradient body + double border.
    const Rect shadow{rect.x + 2.0f, rect.y + 4.0f, rect.width, rect.height};
    draw_.add_rect_filled(shadow, Color{theme_.shadow.r, theme_.shadow.g, theme_.shadow.b,
                                        theme_.shadow.a * 0.5f},
                          theme_.window_rounding);
    if (theme_.glass > 0.01f && theme_.glass_blur > 0.01f) {
        draw_.add_glass_panel(rect, theme_.glass_tint, theme_.window_rounding,
                              theme_.glass_blur * theme_.glass);
    }
    draw_.add_rect_filled_gradient(rect, theme_.panel_bg_top, theme_.panel_bg,
                                   theme_.window_rounding);
    if (theme_.glass > 0.01f) {
        gloss_top(rect, theme_.window_rounding, theme_.gloss * theme_.glass * 0.8f);
    }
    rim_light(rect, theme_.window_rounding);
}

void Painter::radio_dot(const Rect& box, bool active, float t) const {
    const float a = ease_smooth(t < 0.0f ? (active ? 1.0f : 0.0f) : t);
    const Vec2 c{box.x + box.width * 0.5f, box.y + box.height * 0.5f};
    const float r = box.width * 0.5f;
    if (theme_.glass > 0.01f && a > 0.01f) {
        draw_.add_circle_filled(c, r + 2.5f,
                                theme_.glow.with_alpha(theme_.glow.a * 0.55f * a), 24);
    }
    draw_.add_circle_filled(c, r, mix(theme_.frame_bg, theme_.accent, a * 0.25f), 24);
    if (theme_.glass > 0.01f) {
        draw_.add_circle_filled({c.x - r * 0.3f, c.y - r * 0.34f}, r * 0.32f,
                                theme_.edge_light.with_alpha(
                                    theme_.edge_light.a * theme_.gloss * 0.7f), 12);
    }
    draw_.add_circle(c, r - 0.5f, mix(theme_.input_border, theme_.accent, a), 24, 1.2f);
    if (a > 0.01f) {
        if (theme_.glass > 0.01f) {
            draw_.add_circle(c, r * 0.74f,
                             theme_.accent.with_alpha(theme_.accent.a * 0.55f * a),
                             20, 1.0f);
        }
        draw_.add_circle_filled(c, r * 0.45f * (0.6f + 0.4f * a),
                                Color{theme_.accent.r, theme_.accent.g, theme_.accent.b, a},
                                20);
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
