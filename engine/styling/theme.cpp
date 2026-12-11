// engine/styling/theme.cpp
#include "engine/styling/theme.h"

#include <cstring>

namespace prism {
namespace {

// A refined dark palette: deep neutral surfaces, soft borders, one accent.
Theme make_dark() {
    Theme t{};
    t.window_bg = Color::rgba8(17, 19, 24);
    t.panel_bg = Color::rgba8(28, 31, 38);
    t.title_bg = Color::rgba8(34, 38, 46);
    t.title_bg_active = Color::rgba8(40, 45, 55);
    t.border = Color::rgba8(255, 255, 255, 26);
    t.shadow = Color::rgba8(0, 0, 0, 110);
    t.text = Color::rgba8(232, 235, 240);
    t.text_dim = Color::rgba8(160, 167, 178);
    t.text_disabled = Color::rgba8(110, 116, 126);
    t.accent = Color::rgba8(93, 141, 255);
    t.accent_hover = Color::rgba8(119, 158, 255);
    t.accent_active = Color::rgba8(76, 118, 235);
    t.button = Color::rgba8(52, 58, 70);
    t.button_hovered = Color::rgba8(66, 73, 88);
    t.button_active = Color::rgba8(44, 49, 60);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(38, 42, 51);
    t.frame_bg_hovered = Color::rgba8(46, 51, 62);
    t.frame_bg_active = Color::rgba8(52, 58, 70);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(48, 53, 64);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(24, 27, 33);
    t.input_border = Color::rgba8(255, 255, 255, 30);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 24);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(41, 46, 58);
    t.button_top = Color::rgba8(63, 70, 85);
    t.accent_top = Color::rgba8(122, 162, 255);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 14);
    t.slider_grab = Color::rgba8(232, 236, 244);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 60);

    t.window_rounding = 10.0f;
    t.window_padding_x = 14.0f;
    t.window_padding_y = 12.0f;
    t.title_bar_height = 34.0f;
    t.item_spacing_x = 10.0f;
    t.item_spacing_y = 8.0f;
    t.item_height = 30.0f;
    t.frame_rounding = 7.0f;
    t.frame_border_size = 1.0f;
    t.separator_thickness = 1.0f;
    t.indent_spacing = 18.0f;
    t.grab_min_size = 12.0f;
    t.shadow_size = 12.0f;
    t.animation_speed = 7.0f;
    t.font_size = 16.0f;
    return t;
}

Theme make_light() {
    Theme t{};
    t.window_bg = Color::rgba8(240, 242, 246);
    t.panel_bg = Color::rgba8(255, 255, 255);
    t.title_bg = Color::rgba8(246, 247, 250);
    t.title_bg_active = Color::rgba8(236, 239, 245);
    t.border = Color::rgba8(15, 20, 30, 30);
    t.shadow = Color::rgba8(30, 36, 50, 60);
    t.text = Color::rgba8(26, 29, 36);
    t.text_dim = Color::rgba8(92, 99, 112);
    t.text_disabled = Color::rgba8(150, 156, 166);
    t.accent = Color::rgba8(48, 102, 230);
    t.accent_hover = Color::rgba8(66, 118, 242);
    t.accent_active = Color::rgba8(38, 86, 205);
    t.button = Color::rgba8(235, 238, 243);
    t.button_hovered = Color::rgba8(224, 228, 236);
    t.button_active = Color::rgba8(210, 215, 226);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(238, 240, 245);
    t.frame_bg_hovered = Color::rgba8(229, 232, 240);
    t.frame_bg_active = Color::rgba8(220, 224, 234);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(222, 226, 234);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(252, 252, 254);
    t.input_border = Color::rgba8(15, 20, 30, 40);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(15, 20, 30, 28);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(252, 252, 254);
    t.button_top = Color::rgba8(245, 247, 251);
    t.accent_top = Color::rgba8(92, 138, 245);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 180);
    t.slider_grab = Color::rgba8(255, 255, 255);
    t.slider_grab_border = Color::rgba8(15, 20, 30, 60);

    t.window_rounding = 10.0f;
    t.window_padding_x = 14.0f;
    t.window_padding_y = 12.0f;
    t.title_bar_height = 34.0f;
    t.item_spacing_x = 10.0f;
    t.item_spacing_y = 8.0f;
    t.item_height = 30.0f;
    t.frame_rounding = 7.0f;
    t.frame_border_size = 1.0f;
    t.separator_thickness = 1.0f;
    t.indent_spacing = 18.0f;
    t.grab_min_size = 12.0f;
    t.shadow_size = 12.0f;
    t.animation_speed = 7.0f;
    t.font_size = 16.0f;
    return t;
}

const Theme kDark = make_dark();
const Theme kLight = make_light();

} // namespace

const Theme& theme_dark() { return kDark; }
const Theme& theme_light() { return kLight; }

const Theme& theme_by_name(const char* name) {
    if (name && std::strcmp(name, "light") == 0) {
        return kLight;
    }
    return kDark;
}

} // namespace prism
