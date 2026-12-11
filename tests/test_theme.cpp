// tests/test_theme.cpp — theme palettes and metrics.
#include "engine/styling/theme.h"
#include "tests/test_framework.h"

#include <cstring>

using namespace prism;

TEST(theme_dark_defaults) {
    const Theme& t = theme_dark();
    CHECK(t.item_height >= 16.0f);
    CHECK(t.title_bar_height > 0.0f);
    CHECK(t.window_rounding >= 0.0f);
    CHECK(t.font_size > 0.0f);
    // Alpha values must be sane.
    CHECK(t.text.a == 1.0f);
    CHECK(t.border.a > 0.0f && t.border.a < 1.0f);
}

TEST(theme_lookup_by_name) {
    CHECK(&theme_by_name("dark") == &theme_dark());
    CHECK(&theme_by_name("light") == &theme_light());
    CHECK(&theme_by_name(nullptr) == &theme_dark());
    CHECK(&theme_by_name("nonsense") == &theme_dark());
}

TEST(theme_light_differs_from_dark) {
    const Theme& d = theme_dark();
    const Theme& l = theme_light();
    CHECK(d.panel_bg.to_u32() != l.panel_bg.to_u32());
    CHECK(d.text.to_u32() != l.text.to_u32());
}
