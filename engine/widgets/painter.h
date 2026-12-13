// engine/widgets/painter.h — theme-aware widget painting primitives.
//
// Shared infrastructure: both the immediate-mode API and the retained-mode
// widget tree render through these routines, guaranteeing identical
// appearance and behavior across paradigms.
#pragma once

#include "engine/core/types.h"
#include "engine/rendering/draw_list.h"
#include "engine/rendering/font.h"
#include "engine/styling/theme.h"

namespace prism::ui {

class Painter {
public:
    Painter(r::DrawList& draw, const r::Font& font, const Theme& theme)
        : draw_(draw), font_(font), theme_(theme) {}

    r::DrawList& draw() const { return draw_; }
    const r::Font& font() const { return font_; }
    const Theme& theme() const { return theme_; }

    Vec2 measure_text(const char* text, const char* text_end = nullptr) const {
        return font_.measure(text, text_end);
    }
    void text(Vec2 pos, const char* text, const char* text_end, Color color) const;
    void text(Vec2 pos, const char* str, Color color) const {
        text(pos, str, nullptr, color);
    }

    // Soft drop shadow + body + border for panels and large surfaces.
    void elevated_panel(const Rect& rect, float rounding) const;
    void panel_background(const Rect& panel, const char* title, bool focused) const;

    // The hover_t/active_t/check_t/focus_t arguments carry animation state
    // in [0, 1]; pass -1 to derive them from the bool flags (static look).
    void button(const Rect& rect, const char* label, bool hovered, bool held,
                float hover_t = -1.0f, float active_t = -1.0f) const;
    void checkbox_box(const Rect& box, bool checked, bool hovered, bool held,
                      float check_t = -1.0f) const;
    void slider_track(const Rect& track, float fraction, const char* value_text,
                      bool hovered, bool held, float hover_t = -1.0f,
                      float active_t = -1.0f) const;
    void input_frame(const Rect& rect, const char* text, const char* text_end,
                     size_t caret_byte, bool focused, float focus_t = -1.0f) const;
    void progress_bar(const Rect& rect, float fraction, const char* overlay) const;
    void separator(const Rect& rect) const;

    // --- v3 widgets (data viz, structure, overlays) ---
    void chevron(Vec2 center, float size, bool down, Color color) const;
    void ring_gauge(const Rect& rect, float fraction, const char* caption,
                    const char* value_text) const;
    void sparkline(const Rect& rect, const float* values, int count, float max_value,
                   Color color, Color fill) const;
    void metric_card(const Rect& rect, const char* label, const char* value,
                     const char* unit, float hover_t) const;
    void scrollbar(const Rect& track, float thumb01, float thumb_size01,
                   float hover_t) const;
    void tab_button(const Rect& rect, const char* label, bool active, float hover_t,
                    float active_t) const;
    void tab_indicator(const Rect& rect, float t) const;
    void toast_card(const Rect& rect, int kind, const char* message, float alpha) const;
    void popup_frame(const Rect& rect, float open_t) const;
    void radio_dot(const Rect& box, bool active, float t) const;

    // Splits "Label##hidden" into visible text (before "##").
    static void split_label(const char* label, const char** text_begin,
                            const char** text_end);

private:
    // --- liquid-glass layer (scaled by theme_.glass; 0 = flat) ---
    void soft_shadow(const Rect& rect, float rounding) const;
    // Frosted backdrop + translucent gradient + rim + gloss.
    void glass_surface(const Rect& rect, float rounding, Color top,
                       Color bottom) const;
    void gloss_top(const Rect& rect, float rounding, float strength) const;
    void inner_shade(const Rect& rect, float rounding, float strength) const;
    // Outer border + inner highlight (always), top rim-light when glass > 0.
    void rim_light(const Rect& rect, float rounding) const;

    r::DrawList& draw_;
    const r::Font& font_;
    const Theme& theme_;
};

} // namespace prism::ui
