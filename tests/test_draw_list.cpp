// tests/test_draw_list.cpp — geometry generation, clipping, commands.
#include "engine/rendering/draw_list.h"
#include "tests/test_framework.h"

using namespace prism;
using namespace prism::r;

TEST(draw_list_reset_and_empty) {
    DrawList list;
    list.reset(Rect{0, 0, 100, 100});
    CHECK(list.vertices.empty());
    CHECK(list.commands.empty());
    CHECK(list.clip_rect().width == 100.0f);
}

TEST(draw_list_rect_filled_creates_quads) {
    DrawList list;
    list.reset(Rect{0, 0, 200, 200});
    list.add_rect_filled(Rect{10, 10, 50, 50}, Color::rgba8(255, 0, 0));
    CHECK(list.vertices.size() == 4);
    CHECK(list.indices.size() == 6);
    CHECK(list.commands.size() == 1);
    CHECK(list.commands[0].index_count == 6);
    CHECK(list.commands[0].texture_id == kTextureIdSolid);
    CHECK((list.vertices[0].rgba >> 24) == 255); // red
}

TEST(draw_list_rounding_tessellates) {
    DrawList list;
    list.reset(Rect{0, 0, 200, 200});
    list.add_rect_filled(Rect{10, 10, 50, 50}, Color::rgba8(255, 255, 255), 8.0f);
    CHECK(list.vertices.size() > 4);   // arcs tessellated
    CHECK(list.indices.size() % 3 == 0);
}

TEST(draw_list_merges_commands_with_same_clip) {
    DrawList list;
    list.reset(Rect{0, 0, 100, 100});
    list.add_rect_filled(Rect{0, 0, 10, 10}, Color{1, 1, 1, 1});
    list.add_rect_filled(Rect{20, 0, 10, 10}, Color{1, 1, 1, 1});
    CHECK(list.commands.size() == 1);
    CHECK(list.commands[0].index_count == 12);
}

TEST(draw_list_clip_stack_splits_commands) {
    DrawList list;
    list.reset(Rect{0, 0, 100, 100});
    list.add_rect_filled(Rect{0, 0, 10, 10}, Color{1, 1, 1, 1});
    list.push_clip_rect(Rect{5, 5, 20, 20});
    list.add_rect_filled(Rect{0, 0, 10, 10}, Color{1, 1, 1, 1});
    CHECK(list.commands.size() == 2);
    CHECK(list.clip_rect().x == 5.0f);
    list.pop_clip_rect();
    CHECK(list.clip_rect().width == 100.0f);

    // Clipping merges with parent: child clip beyond parent clamps.
    list.push_clip_rect(Rect{50, 50, 200, 200});
    CHECK(list.clip_rect().width == 50.0f);
    list.pop_clip_rect();
}

TEST(draw_list_degenerate_clip_drops_geometry) {
    DrawList list;
    list.reset(Rect{0, 0, 100, 100});
    list.push_clip_rect(Rect{10, 10, 0, 0});
    list.add_rect_filled(Rect{0, 0, 10, 10}, Color{1, 1, 1, 1});
    CHECK(list.vertices.empty());
    list.pop_clip_rect();
}

TEST(draw_list_line_and_circle) {
    DrawList list;
    list.reset(Rect{0, 0, 100, 100});
    list.add_line({0, 0}, {50, 50}, Color{1, 1, 1, 1}, 2.0f);
    list.add_circle_filled({50, 50}, 10.0f, Color{1, 1, 1, 1}, 8);
    CHECK(list.indices.size() == 6 + 3 * 6); // quad + 6 fan triangles
}
