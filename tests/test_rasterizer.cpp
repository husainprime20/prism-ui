// tests/test_rasterizer.cpp — CPU renderer pixel-level behavior.
#include "backends/software/rasterizer.h"
#include "tests/test_framework.h"

#include <vector>

using namespace prism;
using namespace prism::r;

namespace {

struct Frame {
    std::vector<uint8_t> pixels;
    sw::RenderTarget target;
    int w = 0, h = 0;

    explicit Frame(int width, int height) : w(width), h(height) {
        pixels.assign(size_t(w) * h * 4, 0);
        target = sw::RenderTarget{pixels.data(), w, h, w * 4};
    }
    const uint8_t* at(int x, int y) const {
        return pixels.data() + (size_t(y) * w + x) * 4;
    }
};

} // namespace

TEST(rasterizer_clear_color) {
    DrawList list;
    list.reset(Rect{0, 0, 32, 32});
    Frame frame(32, 32);
    sw::render(list, nullptr, 0, 0, frame.target, Color::rgba8(10, 20, 30, 255));
    const uint8_t* p = frame.at(16, 16);
    CHECK(p[0] == 10);
    CHECK(p[1] == 20);
    CHECK(p[2] == 30);
    CHECK(p[3] == 255);
}

TEST(rasterizer_fills_rect) {
    DrawList list;
    list.reset(Rect{0, 0, 64, 64});
    list.add_rect_filled(Rect{16, 16, 32, 32}, Color::rgba8(255, 0, 0, 255));
    Frame frame(64, 64);
    sw::render(list, nullptr, 0, 0, frame.target, Color::rgba8(0, 0, 0, 255));

    const uint8_t* inside = frame.at(32, 32);
    CHECK(inside[0] == 255 && inside[1] == 0 && inside[2] == 0);
    const uint8_t* outside = frame.at(4, 4);
    CHECK(outside[0] == 0);
    // Edge pixel: anti-aliased (partial coverage) or full, but not background-only
    // at the exact boundary.
    const uint8_t* edge = frame.at(16, 32);
    CHECK(edge[0] > 100);
}

TEST(rasterizer_alpha_blending) {
    DrawList list;
    list.reset(Rect{0, 0, 16, 16});
    list.add_rect_filled(Rect{0, 0, 16, 16}, Color::rgba8(255, 255, 255, 128));
    Frame frame(16, 16);
    sw::render(list, nullptr, 0, 0, frame.target, Color::rgba8(0, 0, 0, 255));
    const uint8_t* p = frame.at(8, 8);
    // 50% white over black ~= 127-128.
    CHECK(p[0] >= 120 && p[0] <= 135);
    CHECK(p[3] == 255);
}

TEST(rasterizer_clip_rect_scissors) {
    DrawList list;
    list.reset(Rect{0, 0, 64, 64});
    list.push_clip_rect(Rect{16, 16, 16, 16});
    list.add_rect_filled(Rect{0, 0, 64, 64}, Color::rgba8(0, 255, 0, 255));
    list.pop_clip_rect();
    Frame frame(64, 64);
    sw::render(list, nullptr, 0, 0, frame.target, Color::rgba8(0, 0, 0, 255));
    CHECK(frame.at(24, 24)[1] == 255); // inside clip: green
    CHECK(frame.at(8, 8)[1] == 0);     // outside clip: black
    CHECK(frame.at(40, 40)[1] == 0);
}

TEST(rasterizer_texture_sampling) {
    // 2x2 atlas: red, green / blue, white — verify bilinear-ish sampling.
    const uint8_t atlas[2 * 2 * 4] = {
        255, 0, 0, 255,   0, 255, 0, 255,
        0, 0, 255, 255,   255, 255, 255, 255,
    };
    DrawList list;
    list.reset(Rect{0, 0, 32, 32});
    list.add_quad_uv(Rect{0, 0, 32, 32}, {0, 0}, {1, 1}, 0xFFFFFFFFu, kTextureIdFontAtlas);
    Frame frame(32, 32);
    sw::render(list, atlas, 2, 2, frame.target, Color::rgba8(0, 0, 0, 255));
    // Corners of the quad sample the atlas corners.
    CHECK(frame.at(1, 1)[0] > 150);      // top-left: red
    CHECK(frame.at(30, 1)[1] > 150);     // top-right: green
    CHECK(frame.at(1, 30)[2] > 150);     // bottom-left: blue
    CHECK(frame.at(30, 30)[0] > 150);    // bottom-right: white
}

TEST(rasterizer_triangle_vertices) {
    DrawList list;
    list.reset(Rect{0, 0, 32, 32});
    // Triangle covering the left half via raw vertices.
    if (list.vertices.size() + 3 <= 65535) {
        list.add_convex_poly(nullptr, 0, Color{1, 1, 1, 1}); // degenerate: no-op
    }
    Vec2 tri[3] = {{0, 0}, {32, 0}, {0, 32}};
    list.add_convex_poly(tri, 3, Color::rgba8(255, 255, 255, 255));
    Frame frame(32, 32);
    sw::render(list, nullptr, 0, 0, frame.target, Color::rgba8(0, 0, 0, 255));
    CHECK(frame.at(2, 2)[0] == 255);   // inside triangle
    CHECK(frame.at(30, 30)[0] == 0);   // outside
}
