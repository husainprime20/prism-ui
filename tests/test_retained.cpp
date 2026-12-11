// tests/test_retained.cpp — retained widget tree: layout math, callbacks,
// event dispatch, rendering.
#include "engine/widgets/retained.h"
#include "tests/test_framework.h"

#include <cstring>
#include <vector>

using namespace prism;

namespace {

prism_event mouse_move(float x, float y) {
    prism_event e{};
    e.type = PRISM_EVENT_MOUSE_MOVE;
    e.data.mouse_move.x = x;
    e.data.mouse_move.y = y;
    return e;
}

prism_event mouse_button(float x, float y, bool pressed) {
    prism_event e{};
    e.type = PRISM_EVENT_MOUSE_BUTTON;
    e.data.mouse_button.x = x;
    e.data.mouse_button.y = y;
    e.data.mouse_button.button = PRISM_MOUSE_BUTTON_LEFT;
    e.data.mouse_button.pressed = pressed ? 1 : 0;
    return e;
}

} // namespace

TEST(retained_layout_vertical_stacking) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    root->set_padding(10.0f);
    root->set_spacing(5.0f);
    auto* label = root->add(std::make_unique<rt::Label>("Hello"));
    auto* button = root->add(std::make_unique<rt::Button>("Press"));
    window.set_layout(std::move(root));
    window.layout();
    window.paint();

    const Rect& lr = label->rect();
    const Rect& br = button->rect();
    CHECK(br.y >= lr.y + lr.height);       // stacked below
    CHECK_NEAR(lr.x, br.x, 0.01);          // same column
    CHECK(br.height > 0.0f);
}

TEST(retained_layout_horizontal) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Horizontal);
    auto* a = root->add(std::make_unique<rt::Button>("A"));
    auto* b = root->add(std::make_unique<rt::Button>("B"));
    window.set_layout(std::move(root));
    window.layout();

    CHECK(b->rect().x >= a->rect().x + a->rect().width - 0.01);
    CHECK_NEAR(a->rect().y, b->rect().y, 0.01);
}

TEST(retained_button_callback) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    auto* button = root->add(std::make_unique<rt::Button>("Fire"));
    int fired = 0;
    static_cast<rt::Button*>(button)->set_on_clicked([&fired]() { ++fired; });
    window.set_layout(std::move(root));
    window.layout();

    const Rect r = button->rect();
    const Vec2 c = r.center();
    window.handle_event(mouse_move(c.x, c.y));
    window.handle_event(mouse_button(c.x, c.y, true));
    window.handle_event(mouse_button(c.x, c.y, false));
    CHECK(fired == 1);

    // Click outside: no fire.
    window.handle_event(mouse_button(2.0f, 2.0f, true));
    window.handle_event(mouse_button(2.0f, 2.0f, false));
    CHECK(fired == 1);
}

TEST(retained_checkbox_updates_value) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    auto* box = root->add(std::make_unique<rt::Checkbox>("Toggle", false));
    bool changed_to = true;
    static_cast<rt::Checkbox*>(box)->set_on_changed([&changed_to](bool v) { changed_to = v; });
    window.set_layout(std::move(root));
    window.layout();

    const Vec2 c = box->rect().center();
    window.handle_event(mouse_move(c.x, c.y));
    window.handle_event(mouse_button(c.x, c.y, true));
    window.handle_event(mouse_button(c.x, c.y, false));
    CHECK(static_cast<rt::Checkbox*>(box)->value() == true);
    CHECK(changed_to == true);
}

TEST(retained_slider_drag_updates_value) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    auto* slider =
        root->add(std::make_unique<rt::SliderFloat>("Level", 0.0f, 0.0f, 1.0f));
    window.set_layout(std::move(root));
    window.layout();
    window.paint(); // paint caches label width for the track rect

    const Rect r = slider->rect();
    const float y = r.y + r.height * 0.5f;
    // Press at the far right of the row -> value near max.
    window.handle_event(mouse_move(r.x + r.width - 2.0f, y));
    window.handle_event(mouse_button(r.x + r.width - 2.0f, y, true));
    CHECK(static_cast<rt::SliderFloat*>(slider)->value() > 0.6f);
    window.handle_event(mouse_button(r.x + r.width - 2.0f, y, false));
}

TEST(retained_nested_layouts) {
    rt::Window window("Test", 400, 300);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    auto row = std::make_unique<rt::Layout>(rt::Layout::Axis::Horizontal);
    auto* a = row->add(std::make_unique<rt::Button>("Left"));
    auto* b = row->add(std::make_unique<rt::Button>("Right"));
    root->add(std::move(row));
    window.set_layout(std::move(root));
    window.layout();

    CHECK(a->rect().x < b->rect().x);
    CHECK_NEAR(a->rect().y, b->rect().y, 0.01);
    // Both are inside the window body.
    CHECK(b->rect().x + b->rect().width <= 400.0f + 1.0f);
}

TEST(retained_render_produces_pixels) {
    rt::Window window("Render", 320, 200);
    auto root = std::make_unique<rt::Layout>(rt::Layout::Axis::Vertical);
    root->add(std::make_unique<rt::Label>("Hello retained world"));
    root->add(std::make_unique<rt::Button>("OK"));
    window.set_layout(std::move(root));

    std::vector<uint8_t> rgba(size_t(320) * 200 * 4);
    window.layout();
    window.paint();
    window.render_software(rgba.data(), 320, 200, 320 * 4);

    // The frame must contain non-background pixels (chrome, text, button).
    size_t non_clear = 0;
    for (size_t i = 0; i < rgba.size(); i += 4) {
        if (rgba[i] != 17 || rgba[i + 1] != 19 || rgba[i + 2] != 24) {
            ++non_clear;
        }
    }
    CHECK(non_clear > 1000);
    CHECK(!window.draw_list().vertices.empty());
}

TEST(retained_theme_switch) {
    rt::Window window("T", 200, 150);
    window.set_theme("light");
    CHECK(window.theme().text.to_u32() == theme_light().text.to_u32());
    window.set_theme("dark");
    CHECK(window.theme().text.to_u32() == theme_dark().text.to_u32());
}
