// engine/styling/theme.cpp
#include "engine/styling/theme.h"

#include <cstring>

namespace prism {
namespace {

void fill_metrics(Theme& t, bool light = false) {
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
    // v3
    t.card_rounding = 10.0f;
    t.grab_rounding = 6.0f;
    t.toggle_width = 38.0f;
    t.toggle_height = 20.0f;
    t.glow_size = 7.0f;
    t.frame_gradient = 1.0f;
    (void)light;
}

// A refined dark palette: deep neutral surfaces, soft borders, one accent.
// Liquid-glass layer (v6): scales the glassmorphism treatment per theme.
// VOID passes nothing -> glass stays 0 (flat, matches the real app).
void apply_glass(Theme& t, float glass, float blur, float gloss, float edge,
                 Color edge_light, Color tint) {
    t.glass = glass;
    t.glass_alpha = 0.55f;
    t.glass_blur = blur;
    t.gloss = gloss;
    t.glass_edge = edge;
    t.edge_light = edge_light;
    t.glass_tint = tint;
}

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

    t.card_bg = Color::rgba8(23, 26, 32);
    t.card_bg_top = Color::rgba8(33, 37, 46);
    t.card_border = Color::rgba8(255, 255, 255, 18);
    t.toggle_track = Color::rgba8(255, 255, 255, 36);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(245, 247, 252);
    t.danger = Color::rgba8(229, 72, 77);
    t.danger_top = Color::rgba8(240, 96, 100);
    t.danger_hover = Color::rgba8(238, 92, 96);
    t.success = Color::rgba8(66, 196, 110);
    t.warning = Color::rgba8(235, 170, 60);
    t.shadow_color = Color::rgba8(0, 0, 0, 90);
    t.glow = Color::rgba8(122, 162, 255, 70);

    apply_glass(t, 0.85f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(24, 28, 42, 130));
    fill_metrics(t);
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

    t.card_bg = Color::rgba8(252, 253, 255);
    t.card_bg_top = Color::rgba8(255, 255, 255);
    t.card_border = Color::rgba8(15, 20, 30, 24);
    t.toggle_track = Color::rgba8(15, 20, 30, 50);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(255, 255, 255);
    t.danger = Color::rgba8(214, 58, 62);
    t.danger_top = Color::rgba8(230, 78, 82);
    t.danger_hover = Color::rgba8(224, 72, 76);
    t.success = Color::rgba8(42, 168, 92);
    t.warning = Color::rgba8(216, 150, 32);
    t.shadow_color = Color::rgba8(30, 36, 50, 50);
    t.glow = Color::rgba8(48, 102, 230, 60);

    apply_glass(t, 0.85f, 12.0f, 0.85f, 0.9f,
                Color::rgba8(255, 255, 255, 215),
                Color::rgba8(255, 255, 255, 150));
    fill_metrics(t, true);
    return t;
}

// VOID-OPTIMIZER design language: near-black surfaces, violet accent.
Theme make_void() {
    Theme t{};
    t.window_bg = Color::rgba8(4, 4, 5);
    t.panel_bg = Color::rgba8(9, 9, 12);
    t.title_bg = Color::rgba8(13, 13, 17);
    t.title_bg_active = Color::rgba8(18, 18, 23);
    t.border = Color::rgba8(255, 255, 255, 12);
    t.shadow = Color::rgba8(0, 0, 0, 130);
    t.text = Color::rgba8(246, 246, 247);
    t.text_dim = Color::rgba8(158, 158, 165);
    t.text_disabled = Color::rgba8(112, 112, 121);
    t.accent = Color::rgba8(107, 79, 242);
    t.accent_hover = Color::rgba8(130, 102, 255);
    t.accent_active = Color::rgba8(88, 62, 210);
    t.button = Color::rgba8(18, 18, 23);
    t.button_hovered = Color::rgba8(27, 27, 34);
    t.button_active = Color::rgba8(14, 14, 18);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(15, 15, 19);
    t.frame_bg_hovered = Color::rgba8(23, 23, 29);
    t.frame_bg_active = Color::rgba8(30, 30, 38);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(31, 31, 38);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(11, 11, 14);
    t.input_border = Color::rgba8(255, 255, 255, 16);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 12);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(13, 13, 17);
    t.button_top = Color::rgba8(26, 26, 33);
    t.accent_top = Color::rgba8(147, 118, 255);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 8);
    t.slider_grab = Color::rgba8(246, 246, 247);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 30);

    t.card_bg = Color::rgba8(9, 9, 12);
    t.card_bg_top = Color::rgba8(15, 15, 19);
    t.card_border = Color::rgba8(255, 255, 255, 12);
    t.toggle_track = Color::rgba8(255, 255, 255, 22);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(246, 246, 247);
    t.danger = Color::rgba8(226, 62, 68);
    t.danger_top = Color::rgba8(238, 84, 90);
    t.danger_hover = Color::rgba8(236, 74, 80);
    t.success = Color::rgba8(72, 199, 116);
    t.warning = Color::rgba8(232, 168, 56);
    t.shadow_color = Color::rgba8(0, 0, 0, 120);
    t.glow = Color::rgba8(147, 118, 255, 80);

    fill_metrics(t);
    t.window_rounding = 10.0f;
    t.card_rounding = 10.0f;
    return t;
}

// Dracula: purple-tinted dark surfaces, pink+violet accents.
Theme make_dracula() {
    Theme t{};
    t.window_bg = Color::rgba8(40, 42, 54);
    t.panel_bg = Color::rgba8(45, 47, 61);
    t.title_bg = Color::rgba8(52, 55, 71);
    t.title_bg_active = Color::rgba8(62, 66, 86);
    t.border = Color::rgba8(255, 255, 255, 22);
    t.shadow = Color::rgba8(0, 0, 0, 110);
    t.text = Color::rgba8(248, 248, 242);
    t.text_dim = Color::rgba8(168, 170, 184);
    t.text_disabled = Color::rgba8(116, 118, 132);
    t.accent = Color::rgba8(189, 147, 249);
    t.accent_hover = Color::rgba8(204, 168, 252);
    t.accent_active = Color::rgba8(164, 122, 232);
    t.button = Color::rgba8(68, 71, 90);
    t.button_hovered = Color::rgba8(82, 85, 108);
    t.button_active = Color::rgba8(58, 61, 79);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(55, 58, 75);
    t.frame_bg_hovered = Color::rgba8(66, 69, 89);
    t.frame_bg_active = Color::rgba8(75, 79, 101);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(68, 71, 90);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(34, 36, 47);
    t.input_border = Color::rgba8(255, 255, 255, 26);
    t.input_text = t.text;
    t.caret = Color::rgba8(255, 121, 198);
    t.separator = Color::rgba8(255, 255, 255, 22);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(55, 58, 75);
    t.button_top = Color::rgba8(82, 85, 108);
    t.accent_top = Color::rgba8(210, 176, 252);
    t.title_accent = Color::rgba8(255, 121, 198);
    t.border_highlight = Color::rgba8(255, 255, 255, 12);
    t.slider_grab = Color::rgba8(255, 121, 198);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 40);

    t.card_bg = Color::rgba8(42, 44, 57);
    t.card_bg_top = Color::rgba8(52, 55, 71);
    t.card_border = Color::rgba8(255, 255, 255, 18);
    t.toggle_track = Color::rgba8(255, 255, 255, 30);
    t.toggle_track_on = Color::rgba8(255, 121, 198);
    t.toggle_knob = Color::rgba8(248, 248, 242);
    t.danger = Color::rgba8(255, 85, 85);
    t.danger_top = Color::rgba8(255, 110, 110);
    t.danger_hover = Color::rgba8(255, 100, 100);
    t.success = Color::rgba8(80, 250, 123);
    t.warning = Color::rgba8(255, 184, 108);
    t.shadow_color = Color::rgba8(0, 0, 0, 95);
    t.glow = Color::rgba8(255, 121, 198, 70);

    apply_glass(t, 0.88f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(32, 24, 54, 135));
    fill_metrics(t);
    return t;
}

// Nord: cool blue-gray surfaces, frost accents.
Theme make_nord() {
    Theme t{};
    t.window_bg = Color::rgba8(46, 52, 64);
    t.panel_bg = Color::rgba8(59, 66, 82);
    t.title_bg = Color::rgba8(67, 76, 94);
    t.title_bg_active = Color::rgba8(76, 86, 106);
    t.border = Color::rgba8(255, 255, 255, 20);
    t.shadow = Color::rgba8(0, 0, 0, 100);
    t.text = Color::rgba8(236, 239, 244);
    t.text_dim = Color::rgba8(180, 190, 204);
    t.text_disabled = Color::rgba8(122, 132, 148);
    t.accent = Color::rgba8(136, 192, 208);
    t.accent_hover = Color::rgba8(160, 210, 224);
    t.accent_active = Color::rgba8(116, 172, 188);
    t.button = Color::rgba8(67, 76, 94);
    t.button_hovered = Color::rgba8(80, 90, 110);
    t.button_active = Color::rgba8(58, 66, 83);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(55, 63, 80);
    t.frame_bg_hovered = Color::rgba8(65, 74, 93);
    t.frame_bg_active = Color::rgba8(75, 85, 105);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(67, 76, 94);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(43, 49, 61);
    t.input_border = Color::rgba8(255, 255, 255, 24);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 20);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(65, 74, 93);
    t.button_top = Color::rgba8(80, 90, 110);
    t.accent_top = Color::rgba8(160, 210, 224);
    t.title_accent = Color::rgba8(143, 188, 187);
    t.border_highlight = Color::rgba8(255, 255, 255, 12);
    t.slider_grab = Color::rgba8(229, 233, 240);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 40);

    t.card_bg = Color::rgba8(52, 59, 75);
    t.card_bg_top = Color::rgba8(61, 69, 87);
    t.card_border = Color::rgba8(255, 255, 255, 16);
    t.toggle_track = Color::rgba8(255, 255, 255, 28);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(236, 239, 244);
    t.danger = Color::rgba8(191, 97, 106);
    t.danger_top = Color::rgba8(208, 118, 126);
    t.danger_hover = Color::rgba8(202, 110, 118);
    t.success = Color::rgba8(163, 190, 140);
    t.warning = Color::rgba8(235, 203, 139);
    t.shadow_color = Color::rgba8(0, 0, 0, 90);
    t.glow = Color::rgba8(136, 192, 208, 70);

    apply_glass(t, 0.85f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(32, 40, 58, 135));
    fill_metrics(t);
    return t;
}

// Emerald: deep green surfaces, mint accent.
Theme make_emerald() {
    Theme t{};
    t.window_bg = Color::rgba8(10, 22, 18);
    t.panel_bg = Color::rgba8(14, 30, 24);
    t.title_bg = Color::rgba8(18, 38, 31);
    t.title_bg_active = Color::rgba8(23, 47, 38);
    t.border = Color::rgba8(255, 255, 255, 18);
    t.shadow = Color::rgba8(0, 0, 0, 110);
    t.text = Color::rgba8(232, 242, 237);
    t.text_dim = Color::rgba8(150, 172, 161);
    t.text_disabled = Color::rgba8(102, 122, 112);
    t.accent = Color::rgba8(52, 211, 153);
    t.accent_hover = Color::rgba8(82, 226, 176);
    t.accent_active = Color::rgba8(38, 180, 130);
    t.button = Color::rgba8(24, 48, 39);
    t.button_hovered = Color::rgba8(31, 60, 49);
    t.button_active = Color::rgba8(20, 40, 33);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(20, 42, 34);
    t.frame_bg_hovered = Color::rgba8(27, 53, 43);
    t.frame_bg_active = Color::rgba8(34, 64, 52);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(31, 60, 49);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(12, 26, 21);
    t.input_border = Color::rgba8(255, 255, 255, 22);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 18);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(21, 45, 37);
    t.button_top = Color::rgba8(33, 63, 51);
    t.accent_top = Color::rgba8(96, 232, 182);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 12);
    t.slider_grab = Color::rgba8(235, 245, 240);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 40);

    t.card_bg = Color::rgba8(14, 30, 24);
    t.card_bg_top = Color::rgba8(20, 42, 34);
    t.card_border = Color::rgba8(255, 255, 255, 16);
    t.toggle_track = Color::rgba8(255, 255, 255, 28);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(240, 250, 245);
    t.danger = Color::rgba8(239, 84, 84);
    t.danger_top = Color::rgba8(246, 106, 106);
    t.danger_hover = Color::rgba8(243, 96, 96);
    t.success = Color::rgba8(74, 222, 128);
    t.warning = Color::rgba8(250, 204, 88);
    t.shadow_color = Color::rgba8(0, 0, 0, 95);
    t.glow = Color::rgba8(52, 211, 153, 70);

    apply_glass(t, 0.88f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(16, 38, 32, 135));
    fill_metrics(t);
    return t;
}

// Ember: warm dark brown-orange, flame accent.
Theme make_ember() {
    Theme t{};
    t.window_bg = Color::rgba8(24, 16, 12);
    t.panel_bg = Color::rgba8(33, 22, 16);
    t.title_bg = Color::rgba8(42, 28, 20);
    t.title_bg_active = Color::rgba8(52, 35, 25);
    t.border = Color::rgba8(255, 255, 255, 16);
    t.shadow = Color::rgba8(0, 0, 0, 115);
    t.text = Color::rgba8(247, 238, 230);
    t.text_dim = Color::rgba8(186, 165, 148);
    t.text_disabled = Color::rgba8(128, 111, 98);
    t.accent = Color::rgba8(251, 146, 60);
    t.accent_hover = Color::rgba8(253, 168, 92);
    t.accent_active = Color::rgba8(230, 122, 40);
    t.button = Color::rgba8(48, 32, 23);
    t.button_hovered = Color::rgba8(61, 41, 29);
    t.button_active = Color::rgba8(40, 27, 19);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(42, 28, 20);
    t.frame_bg_hovered = Color::rgba8(53, 36, 25);
    t.frame_bg_active = Color::rgba8(64, 44, 30);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(61, 41, 29);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(28, 19, 13);
    t.input_border = Color::rgba8(255, 255, 255, 22);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 16);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(40, 27, 19);
    t.button_top = Color::rgba8(61, 41, 29);
    t.accent_top = Color::rgba8(254, 178, 102);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 10);
    t.slider_grab = Color::rgba8(252, 242, 232);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 36);

    t.card_bg = Color::rgba8(33, 22, 16);
    t.card_bg_top = Color::rgba8(42, 28, 20);
    t.card_border = Color::rgba8(255, 255, 255, 14);
    t.toggle_track = Color::rgba8(255, 255, 255, 26);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(252, 244, 236);
    t.danger = Color::rgba8(248, 82, 82);
    t.danger_top = Color::rgba8(252, 104, 104);
    t.danger_hover = Color::rgba8(250, 94, 94);
    t.success = Color::rgba8(122, 206, 106);
    t.warning = Color::rgba8(252, 192, 84);
    t.shadow_color = Color::rgba8(0, 0, 0, 100);
    t.glow = Color::rgba8(251, 146, 60, 75);

    apply_glass(t, 0.88f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(44, 26, 20, 135));
    fill_metrics(t);
    return t;
}

// Violet: purple-tinted dark, orchid accent.
Theme make_violet() {
    Theme t{};
    t.window_bg = Color::rgba8(20, 14, 32);
    t.panel_bg = Color::rgba8(28, 20, 44);
    t.title_bg = Color::rgba8(36, 26, 56);
    t.title_bg_active = Color::rgba8(45, 33, 70);
    t.border = Color::rgba8(255, 255, 255, 18);
    t.shadow = Color::rgba8(0, 0, 0, 115);
    t.text = Color::rgba8(240, 234, 250);
    t.text_dim = Color::rgba8(168, 156, 192);
    t.text_disabled = Color::rgba8(114, 104, 136);
    t.accent = Color::rgba8(167, 122, 255);
    t.accent_hover = Color::rgba8(188, 150, 255);
    t.accent_active = Color::rgba8(143, 98, 235);
    t.button = Color::rgba8(40, 29, 63);
    t.button_hovered = Color::rgba8(51, 37, 80);
    t.button_active = Color::rgba8(33, 24, 52);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(36, 26, 56);
    t.frame_bg_hovered = Color::rgba8(46, 34, 71);
    t.frame_bg_active = Color::rgba8(56, 42, 86);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(51, 37, 80);
    t.slider_fill = t.accent;
    t.input_bg = Color::rgba8(24, 17, 38);
    t.input_border = Color::rgba8(255, 255, 255, 22);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 18);
    t.progress_fill = t.accent;

    t.panel_bg_top = Color::rgba8(36, 26, 56);
    t.button_top = Color::rgba8(51, 37, 80);
    t.accent_top = Color::rgba8(196, 166, 255);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 12);
    t.slider_grab = Color::rgba8(243, 238, 252);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 40);

    t.card_bg = Color::rgba8(28, 20, 44);
    t.card_bg_top = Color::rgba8(37, 27, 58);
    t.card_border = Color::rgba8(255, 255, 255, 16);
    t.toggle_track = Color::rgba8(255, 255, 255, 28);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(246, 242, 253);
    t.danger = Color::rgba8(244, 88, 122);
    t.danger_top = Color::rgba8(249, 110, 142);
    t.danger_hover = Color::rgba8(247, 100, 132);
    t.success = Color::rgba8(96, 214, 158);
    t.warning = Color::rgba8(246, 190, 92);
    t.shadow_color = Color::rgba8(0, 0, 0, 100);
    t.glow = Color::rgba8(167, 122, 255, 75);

    apply_glass(t, 0.88f, 11.0f, 0.9f, 0.9f,
                Color::rgba8(255, 255, 255, 85),
                Color::rgba8(34, 26, 56, 135));
    fill_metrics(t);
    return t;
}

// Aurora: liquid-glass showcase - deep indigo with cyan/violet glow.
Theme make_aurora() {
    Theme t{};
    t.window_bg = Color::rgba8(10, 10, 28);
    t.panel_bg = Color::rgba8(22, 20, 48);
    t.title_bg = Color::rgba8(28, 26, 62);
    t.title_bg_active = Color::rgba8(38, 34, 82);
    t.border = Color::rgba8(140, 160, 255, 40);
    t.shadow = Color::rgba8(0, 0, 20, 140);
    t.text = Color::rgba8(236, 240, 255);
    t.text_dim = Color::rgba8(162, 172, 210);
    t.text_disabled = Color::rgba8(108, 116, 155);
    t.accent = Color::rgba8(90, 200, 250);
    t.accent_hover = Color::rgba8(150, 170, 255);
    t.accent_active = Color::rgba8(120, 130, 240);
    t.button = Color::rgba8(44, 42, 88);
    t.button_hovered = Color::rgba8(60, 58, 116);
    t.button_active = Color::rgba8(36, 34, 74);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(32, 30, 66);
    t.frame_bg_hovered = Color::rgba8(42, 40, 88);
    t.frame_bg_active = Color::rgba8(52, 48, 104);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(38, 36, 78);
    t.slider_fill = t.accent;
    t.slider_grab = Color::rgba8(240, 245, 255);
    t.slider_grab_border = Color::rgba8(255, 255, 255, 70);
    t.input_bg = Color::rgba8(26, 24, 56);
    t.input_border = Color::rgba8(140, 160, 255, 50);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(255, 255, 255, 26);
    t.progress_fill = t.accent;
    t.panel_bg_top = Color::rgba8(34, 32, 74);
    t.button_top = Color::rgba8(62, 60, 120);
    t.accent_top = Color::rgba8(150, 225, 255);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 46);
    t.card_bg = Color::rgba8(26, 24, 56);
    t.card_bg_top = Color::rgba8(38, 36, 82);
    t.card_border = Color::rgba8(150, 170, 255, 40);
    t.toggle_track = Color::rgba8(52, 50, 100);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(245, 248, 255);
    t.danger = Color::rgba8(255, 95, 125);
    t.danger_top = Color::rgba8(255, 140, 165);
    t.danger_hover = Color::rgba8(255, 120, 150);
    t.success = Color::rgba8(95, 230, 180);
    t.warning = Color::rgba8(255, 200, 90);
    t.shadow_color = Color::rgba8(10, 6, 40, 160);
    t.glow = Color::rgba8(90, 200, 250, 90);
    t.window_rounding = 14.0f;
    t.window_padding_x = 12.0f;
    t.window_padding_y = 12.0f;
    t.title_bar_height = 34.0f;
    t.item_spacing_x = 10.0f;
    t.item_spacing_y = 8.0f;
    t.item_height = 30.0f;
    t.frame_rounding = 10.0f;
    t.frame_border_size = 1.0f;
    t.separator_thickness = 1.0f;
    t.indent_spacing = 18.0f;
    t.grab_min_size = 12.0f;
    t.shadow_size = 18.0f;
    t.card_rounding = 14.0f;
    t.grab_rounding = 9.0f;
    t.toggle_width = 48.0f;
    t.toggle_height = 24.0f;
    t.glow_size = 12.0f;
    t.frame_gradient = 0.75f;
    t.animation_speed = 12.0f;
    t.font_size = 15.0f;
    apply_glass(t, 1.0f, 14.0f, 1.0f, 1.0f, Color::rgba8(255, 255, 255, 95),
                Color::rgba8(30, 22, 66, 135));
    return t;
}

// Frost: bright liquid glass - frosted white-blue, high-key lighting.
Theme make_frost() {
    Theme t{};
    t.window_bg = Color::rgba8(214, 224, 242);
    t.panel_bg = Color::rgba8(240, 245, 252);
    t.title_bg = Color::rgba8(228, 235, 248);
    t.title_bg_active = Color::rgba8(218, 228, 246);
    t.border = Color::rgba8(255, 255, 255, 140);
    t.shadow = Color::rgba8(60, 80, 120, 70);
    t.text = Color::rgba8(32, 42, 62);
    t.text_dim = Color::rgba8(92, 106, 130);
    t.text_disabled = Color::rgba8(150, 160, 178);
    t.accent = Color::rgba8(60, 120, 255);
    t.accent_hover = Color::rgba8(90, 145, 255);
    t.accent_active = Color::rgba8(45, 95, 225);
    t.button = Color::rgba8(235, 241, 251);
    t.button_hovered = Color::rgba8(225, 233, 248);
    t.button_active = Color::rgba8(210, 222, 244);
    t.button_text = t.text;
    t.frame_bg = Color::rgba8(252, 253, 255);
    t.frame_bg_hovered = Color::rgba8(244, 248, 255);
    t.frame_bg_active = Color::rgba8(232, 240, 255);
    t.check_mark = Color::rgba8(255, 255, 255);
    t.slider_track = Color::rgba8(200, 212, 232);
    t.slider_fill = t.accent;
    t.slider_grab = Color::rgba8(255, 255, 255);
    t.slider_grab_border = Color::rgba8(120, 150, 210, 90);
    t.input_bg = Color::rgba8(252, 253, 255);
    t.input_border = Color::rgba8(160, 185, 230, 120);
    t.input_text = t.text;
    t.caret = t.accent;
    t.separator = Color::rgba8(90, 110, 150, 30);
    t.progress_fill = t.accent;
    t.panel_bg_top = Color::rgba8(252, 253, 255);
    t.button_top = Color::rgba8(255, 255, 255);
    t.accent_top = Color::rgba8(150, 190, 255);
    t.title_accent = t.accent;
    t.border_highlight = Color::rgba8(255, 255, 255, 220);
    t.card_bg = Color::rgba8(246, 249, 254);
    t.card_bg_top = Color::rgba8(255, 255, 255);
    t.card_border = Color::rgba8(255, 255, 255, 180);
    t.toggle_track = Color::rgba8(190, 205, 228);
    t.toggle_track_on = t.accent;
    t.toggle_knob = Color::rgba8(255, 255, 255);
    t.danger = Color::rgba8(235, 80, 100);
    t.danger_top = Color::rgba8(250, 130, 150);
    t.danger_hover = Color::rgba8(245, 105, 125);
    t.success = Color::rgba8(50, 190, 140);
    t.warning = Color::rgba8(245, 180, 60);
    t.shadow_color = Color::rgba8(50, 75, 120, 90);
    t.glow = Color::rgba8(60, 120, 255, 70);
    t.window_rounding = 16.0f;
    t.window_padding_x = 12.0f;
    t.window_padding_y = 12.0f;
    t.title_bar_height = 34.0f;
    t.item_spacing_x = 10.0f;
    t.item_spacing_y = 8.0f;
    t.item_height = 30.0f;
    t.frame_rounding = 12.0f;
    t.frame_border_size = 1.0f;
    t.separator_thickness = 1.0f;
    t.indent_spacing = 18.0f;
    t.grab_min_size = 12.0f;
    t.shadow_size = 20.0f;
    t.card_rounding = 16.0f;
    t.grab_rounding = 10.0f;
    t.toggle_width = 50.0f;
    t.toggle_height = 26.0f;
    t.glow_size = 13.0f;
    t.frame_gradient = 0.85f;
    t.animation_speed = 12.0f;
    t.font_size = 15.0f;
    apply_glass(t, 1.0f, 16.0f, 1.0f, 1.0f, Color::rgba8(255, 255, 255, 200),
                Color::rgba8(235, 242, 255, 120));
    return t;
}

const Theme kDark = make_dark();
const Theme kLight = make_light();
const Theme kVoid = make_void();
const Theme kDracula = make_dracula();
const Theme kNord = make_nord();
const Theme kEmerald = make_emerald();
const Theme kEmber = make_ember();
const Theme kViolet = make_violet();
const Theme kAurora = make_aurora();
const Theme kFrost = make_frost();

} // namespace

const Theme& theme_dark() { return kDark; }
const Theme& theme_light() { return kLight; }
const Theme& theme_void() { return kVoid; }
const Theme& theme_dracula() { return kDracula; }
const Theme& theme_nord() { return kNord; }
const Theme& theme_aurora() { return kAurora; }
const Theme& theme_frost() { return kFrost; }

const Theme& theme_by_name(const char* name) {
    if (name) {
        if (std::strcmp(name, "light") == 0) return kLight;
        if (std::strcmp(name, "void") == 0) return kVoid;
        if (std::strcmp(name, "dracula") == 0) return kDracula;
        if (std::strcmp(name, "nord") == 0) return kNord;
        if (std::strcmp(name, "emerald") == 0) return kEmerald;
        if (std::strcmp(name, "ember") == 0) return kEmber;
        if (std::strcmp(name, "violet") == 0) return kViolet;
        if (std::strcmp(name, "aurora") == 0) return kAurora;
        if (std::strcmp(name, "frost") == 0) return kFrost;
    }
    return kDark;
}

} // namespace prism
