// tests/test_font.cpp — font atlas, metrics, text measurement.
#include "engine/rendering/draw_list.h"
#include "engine/rendering/font.h"
#include "tests/test_framework.h"

#include <cstring>

using namespace prism;
using namespace prism::r;

TEST(default_font_embedded) {
    size_t size = 0;
    const void* ttf = default_font_ttf(&size);
    CHECK(ttf != nullptr);
    CHECK(size > 10000); // real TrueType data
}

TEST(font_atlas_build) {
    Font font;
    size_t size = 0;
    const void* ttf = default_font_ttf(&size);
    CHECK(font.load_from_memory(ttf, size, 16.0f));
    CHECK(font.valid());
    CHECK(font.atlas_width() >= 256);
    CHECK(font.atlas_height() >= 256);
    CHECK(font.atlas_pixels() != nullptr);

    // The atlas must actually contain glyph coverage.
    const uint8_t* px = font.atlas_pixels();
    size_t covered = 0;
    const size_t total = size_t(font.atlas_width()) * size_t(font.atlas_height());
    for (size_t i = 0; i < total; ++i) {
        if (px[i * 4 + 3] > 0) {
            ++covered;
        }
    }
    CHECK(covered > 1000);
}

TEST(font_metrics_and_measure) {
    Font font;
    size_t size = 0;
    const void* ttf = default_font_ttf(&size);
    CHECK(font.load_from_memory(ttf, size, 16.0f));
    CHECK(font.line_height() > 10.0f && font.line_height() < 40.0f);
    CHECK(font.ascent() > 0.0f);

    const Vec2 wide = font.measure("MMMM");
    const Vec2 narrow = font.measure("MM");
    CHECK(wide.x > narrow.x);
    CHECK_NEAR(wide.x, narrow.x * 2.0, 1.5); // roughly proportional

    const Vec2 empty = font.measure("");
    CHECK(empty.x == 0.0f);

    // Fallback: unmapped codepoints must not crash and must advance.
    const Vec2 boxy = font.measure("\xE2\x82\xAC"); // € not in atlas range
    CHECK(boxy.x > 0.0f);
}

TEST(font_caret_index) {
    Font font;
    size_t size = 0;
    const void* ttf = default_font_ttf(&size);
    CHECK(font.load_from_memory(ttf, size, 16.0f));
    const char* text = "Hello";
    // Click before the first glyph -> 0; far right -> end.
    CHECK(font.caret_index_at_x(text, text + 5, -10.0f) == 0);
    CHECK(font.caret_index_at_x(text, text + 5, 10000.0f) == 5);
    // Middle position lands on a valid boundary.
    const size_t mid = font.caret_index_at_x(text, text + 5, 20.0f);
    CHECK(mid <= 5);
}

TEST(utf8_roundtrip_with_draw) {
    // Text drawing with multi-byte input must not crash and must emit quads.
    Font font;
    size_t size = 0;
    const void* ttf = default_font_ttf(&size);
    CHECK(font.load_from_memory(ttf, size, 16.0f));
    DrawList list;
    list.reset(Rect{0, 0, 400, 100});
    list.add_text(font, {5, 5}, Color{1, 1, 1, 1}, "A\xC3\xA9");
    CHECK(list.vertices.size() >= 8); // two glyph quads
    CHECK(list.commands.size() == 1);
    CHECK(list.commands[0].texture_id == kTextureIdFontAtlas);
}
