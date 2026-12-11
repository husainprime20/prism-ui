// tests/test_core.cpp — core types, hashing, status strings, versioning.
#include "engine/core/types.h"
#include "engine/rendering/font.h"
#include "include/prismgui/prismgui.h"
#include "tests/test_framework.h"

#include <cstring>

using namespace prism;

TEST(vec2_math) {
    const Vec2 a{1.0f, 2.0f}, b{3.0f, -1.0f};
    CHECK((a + b) == Vec2(4.0f, 1.0f));
    CHECK((a - b) == Vec2(-2.0f, 3.0f));
    CHECK((a * 2.0f) == Vec2(2.0f, 4.0f));
    CHECK_NEAR(Vec2(3.0f, 4.0f).length(), 5.0, 1e-6);
}

TEST(rect_ops) {
    const Rect r{10.0f, 10.0f, 20.0f, 20.0f};
    CHECK(r.contains({15.0f, 15.0f}));
    CHECK(!r.contains({30.0f, 15.0f}));
    CHECK(!r.contains({10.0f + 20.0f, 10.0f})); // max edge exclusive

    const Rect i = r.intersect(Rect{20.0f, 0.0f, 50.0f, 50.0f});
    CHECK(i.x == 20.0f && i.y == 10.0f);
    CHECK_NEAR(i.width, 10.0, 1e-6);
    CHECK_NEAR(i.height, 20.0, 1e-6);

    const Rect none = r.intersect(Rect{100.0f, 100.0f, 5.0f, 5.0f});
    CHECK(none.empty());
    CHECK(r.expand(5.0f).contains({5.0f, 5.0f}));
}

TEST(color_packing) {
    const Color c = Color::rgba8(255, 128, 0, 255);
    const uint32_t packed = c.to_u32();
    CHECK(packed == 0xFF8000FFu);
    const Color back = Color::from_u32(packed);
    CHECK_NEAR(back.r, 1.0, 1e-6);
    CHECK_NEAR(back.g, 128.0 / 255.0, 1e-6);
    CHECK_NEAR(back.b, 0.0, 1e-6);

    // Round trip through the C ABI helpers.
    const prism_color pc = prism_color_rgba8(10, 20, 30, 40);
    CHECK_NEAR(pc.r, 10.0 / 255.0, 1e-6);
    const uint32_t abi_packed = prism_color_to_rgba8(pc);
    CHECK(((abi_packed >> 24) & 0xFF) == 10);
    CHECK(((abi_packed >> 16) & 0xFF) == 20);
    CHECK(((abi_packed >> 8) & 0xFF) == 30);
    CHECK((abi_packed & 0xFF) == 40);
}

TEST(hash_stability) {
    // FNV-1a 32 of "Hello" — must be stable across runs/platforms (widget
    // ids and saved UI state depend on it).
    CHECK(hash_string("Hello") == 0xF55C314Bu);
    CHECK(hash_string("Hello", 123) != hash_string("Hello", 321));
    CHECK(hash_bytes("Hello", 5) == hash_string("Hello"));
}

TEST(status_and_version) {
    CHECK(std::strcmp(prism_status_string(PRISM_OK), "PRISM_OK") == 0);
    CHECK(std::strcmp(prism_status_string(PRISM_ERR_FONT), "PRISM_ERR_FONT") == 0);
    CHECK(prism_abi_version() == PRISM_ABI_VERSION);
    CHECK(std::strcmp(prism_version_string(), "0.1.0") == 0);
}

TEST(utf8_decode) {
    // Exercise the engine-side decoder used by text rendering.
    const char* text = "A\xC3\xA9\xE2\x82\xAC"; // A é €
    const char* cursor = text;
    const char* end = text + std::strlen(text);
    CHECK(prism::r::utf8_next(&cursor, end) == 'A');
    CHECK(prism::r::utf8_next(&cursor, end) == 0xE9);
    CHECK(prism::r::utf8_next(&cursor, end) == 0x20AC);
    CHECK(prism::r::utf8_next(&cursor, end) == 0);
}
