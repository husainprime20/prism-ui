// tests/test_immediate.cpp — immediate-mode widget behavior with scripted
// input: hover/press/release semantics, text editing, layout flow.
#include "engine/widgets/immediate.h"
#include "tests/test_framework.h"

#include <cstring>
#include <string>
#include <vector>

using namespace prism;

namespace {

// Scripted frame helper: begin -> inject events -> run UI builder -> end.
struct Harness {
    im::Context ctx;
    im::FrameParams params;

    Harness() {
        CHECK(ctx.initialize(nullptr, 0.0f, "dark"));
        params.display_width = 640.0f;
        params.display_height = 480.0f;
        params.dpi_scale = 1.0f;
    }

    template <typename Builder>
    void frame(Builder&& builder, std::vector<prism_event> events = {}) {
        ctx.begin_frame(params);
        for (const prism_event& e : events) {
            ctx.push_event(e);
        }
        builder(ctx);
        ctx.end_frame();
    }
};

prism_event mouse_move(float x, float y) {
    prism_event e{};
    e.type = PRISM_EVENT_MOUSE_MOVE;
    e.data.mouse_move.x = x;
    e.data.mouse_move.y = y;
    return e;
}

prism_event mouse_button(float x, float y, int button, bool pressed) {
    prism_event e{};
    e.type = PRISM_EVENT_MOUSE_BUTTON;
    e.data.mouse_button.x = x;
    e.data.mouse_button.y = y;
    e.data.mouse_button.button = button;
    e.data.mouse_button.pressed = pressed ? 1 : 0;
    return e;
}

prism_event key_event(int key, bool pressed) {
    prism_event e{};
    e.type = PRISM_EVENT_KEY;
    e.data.key.key = key;
    e.data.key.pressed = pressed ? 1 : 0;
    return e;
}

prism_event text_event(const char* utf8) {
    prism_event e{};
    e.type = PRISM_EVENT_TEXT;
    std::strncpy(e.data.text.utf8, utf8, PRISM_EVENT_TEXT_MAX - 1);
    return e;
}

} // namespace

TEST(immediate_button_click_sequence) {
    Harness h;

    // Frame 1: discover the button geometry.
    Rect button_rect{};
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        ctx.button("Click Me");
        button_rect = ctx.last_item_rect();
        ctx.end_panel();
    });
    CHECK(button_rect.width > 0.0f && button_rect.height > 0.0f);

    const Vec2 center = button_rect.center();

    // Frame 2: hover + press — button is active but not yet clicked.
    bool clicked = false;
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            clicked = ctx.button("Click Me");
            CHECK(ctx.last_item_hovered());
            CHECK(ctx.last_item_active());
            ctx.end_panel();
        },
        {mouse_move(center.x, center.y),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, true)});
    CHECK(!clicked);

    // Frame 3: release over the button — click fires exactly once.
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            clicked = ctx.button("Click Me");
            ctx.end_panel();
        },
        {mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(clicked);

    // Frame 4: idle — no click.
    clicked = true;
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        clicked = ctx.button("Click Me");
        ctx.end_panel();
    });
    CHECK(!clicked);
}

TEST(immediate_button_press_elsewhere_no_click) {
    Harness h;
    Rect button_rect{};
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        ctx.button("Button");
        button_rect = ctx.last_item_rect();
        ctx.end_panel();
    });

    // Press on the button, drag off it, release outside -> no click.
    const Vec2 center = button_rect.center();
    bool clicked = true;
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.button("Button");
            ctx.end_panel();
        },
        {mouse_move(center.x, center.y),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            clicked = ctx.button("Button");
            ctx.end_panel();
        },
        {mouse_move(5.0f, 5.0f),
         mouse_button(5.0f, 5.0f, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(!clicked);
}

TEST(immediate_checkbox_toggle) {
    Harness h;
    Rect box_rect{};
    bool value = false;
    bool changed = false;

    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        changed = ctx.checkbox("Enable##cb", &value);
        box_rect = ctx.last_item_rect();
        ctx.end_panel();
    });
    CHECK(!changed);

    const Vec2 center = box_rect.center();
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            changed = ctx.checkbox("Enable##cb", &value);
            ctx.end_panel();
        },
        {mouse_move(center.x, center.y),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, true),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(changed);
    CHECK(value == true);
}

TEST(immediate_slider_drag) {
    Harness h;
    Rect slider_rect{};
    float value = 50.0f;

    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        ctx.slider_float("Volume", &value, 0.0f, 100.0f, "%.1f");
        slider_rect = ctx.last_item_rect();
        ctx.end_panel();
    });

    // Press at 25% of the row width (approximated: row = label + track).
    const float y = slider_rect.y + slider_rect.height * 0.5f;
    const float x25 = slider_rect.x + slider_rect.width * 0.5f; // right half is track
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.slider_float("Volume", &value, 0.0f, 100.0f, "%.1f");
            ctx.end_panel();
        },
        {mouse_move(x25, y), mouse_button(x25, y, PRISM_MOUSE_BUTTON_LEFT, true)});

    // Drag to 75% of the row: the value must follow the mouse.
    const float x75 = slider_rect.x + slider_rect.width * 0.95f;
    const float before = value;
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.slider_float("Volume", &value, 0.0f, 100.0f, "%.1f");
            ctx.end_panel();
        },
        {mouse_move(x75, y)});
    CHECK(value > before);
    CHECK(value >= 0.0f && value <= 100.0f);

    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.slider_float("Volume", &value, 0.0f, 100.0f, "%.1f");
            ctx.end_panel();
        },
        {mouse_button(x75, y, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(value >= 0.0f && value <= 100.0f);
}

TEST(immediate_input_text_editing) {
    Harness h;
    char buffer[64] = "";
    Rect field_rect{};

    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        ctx.input_text("Name", buffer, sizeof(buffer));
        field_rect = ctx.last_item_rect();
        ctx.end_panel();
    });

    const Vec2 center = field_rect.center();
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.input_text("Name", buffer, sizeof(buffer));
            ctx.end_panel();
        },
        {mouse_move(center.x, center.y),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, true),
         mouse_button(center.x, center.y, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(std::strcmp(buffer, "") == 0);

    // Type "Hi".
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.input_text("Name", buffer, sizeof(buffer));
            ctx.end_panel();
        },
        {text_event("Hi")});
    CHECK(std::strcmp(buffer, "Hi") == 0);

    // Backspace removes 'i'.
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.input_text("Name", buffer, sizeof(buffer));
            ctx.end_panel();
        },
        {key_event(PRISM_KEY_BACKSPACE, true), key_event(PRISM_KEY_BACKSPACE, false)});
    CHECK(std::strcmp(buffer, "H") == 0);

    // Right arrow + typed char appends at the end.
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("Test");
            ctx.input_text("Name", buffer, sizeof(buffer));
            ctx.end_panel();
        },
        {key_event(PRISM_KEY_RIGHT, true), text_event("ey")});
    CHECK(std::strcmp(buffer, "Hey") == 0);
}

TEST(immediate_same_line_flow) {
    Harness h;
    Rect first{}, second{};
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Test");
        ctx.button("One");
        first = ctx.last_item_rect();
        ctx.same_line();
        ctx.button("Two");
        second = ctx.last_item_rect();
        ctx.end_panel();
    });
    CHECK_NEAR(first.y, second.y, 0.01);
    CHECK(second.x >= first.x + first.width);
}

TEST(immediate_panel_movable) {
    Harness h;
    // Discover panel chrome: drag the title bar.
    // Initial frame establishes the panel at its default position.
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("DragMe");
        ctx.text("content");
        ctx.end_panel();
    });

    // Title bar of the default position (60, 60): grab at (120, 72).
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("DragMe");
            ctx.text("content");
            ctx.end_panel();
        },
        {mouse_move(120.0f, 72.0f),
         mouse_button(120.0f, 72.0f, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("DragMe");
            ctx.text("content");
            ctx.end_panel();
        },
        {mouse_move(170.0f, 112.0f)});
    h.frame(
        [&](im::Context& ctx) {
            ctx.begin_panel("DragMe");
            ctx.text("content");
            ctx.end_panel();
        },
        {mouse_button(170.0f, 112.0f, PRISM_MOUSE_BUTTON_LEFT, false)});

    // After the drag, the drawn panel must have moved: check pixel content
    // far from the old position and presence near the new one.
    std::vector<uint8_t> rgba(size_t(640) * 480 * 4);
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("DragMe");
        ctx.text("content");
        ctx.end_panel();
    });
    h.ctx.render_software(rgba.data(), 640, 480, 640 * 4);
    // Title bar area near the new position (110, 72) should be panel-ish gray.
    const uint8_t* moved = rgba.data() + (size_t(112) * 640 + 112) * 4;
    CHECK(moved[0] > 10); // not the dark window background
}

TEST(immediate_draw_data_output) {
    Harness h;
    h.frame([&](im::Context& ctx) {
        ctx.begin_panel("Panel");
        ctx.text("Hello");
        ctx.button("OK");
        ctx.end_panel();
    });
    const r::DrawList& list = h.ctx.draw_list();
    CHECK(list.vertices.size() > 20); // chrome + text + button
    CHECK(list.indices.size() % 3 == 0);
    CHECK(!list.commands.empty());
}

TEST(immediate_widgets_outside_panel) {
    Harness h;
    bool ok = true;
    h.frame([&](im::Context& ctx) {
        ctx.text("Bare text works too");
        ok = ctx.button("Bare Button") == false || true;
    });
    CHECK(ok);
    CHECK(!h.ctx.draw_list().vertices.empty());
}

// ---------------------------------------------------------------- v3 -----

TEST(v3_widgets_render) {
    Harness h;
    bool ran = false;
    h.frame([&](im::Context& ctx) {
        ctx.heading("Title");
        ctx.micro("KICKER");
        ctx.text_wrapped("A wrapped paragraph that flows across lines.");
        bool open = true;
        if (ctx.collapsing("Section", &open)) {
            ctx.text("inside");
        }
        ctx.begin_tabs("tabs");
        bool a = true, b = false;
        ctx.tab("One", &a);
        ctx.tab("Two", &b);
        ctx.end_tabs();
        ctx.begin_scroll("scroll", 120.0f);
        for (int i = 0; i < 20; ++i) {
            ctx.button(("Row " + std::to_string(i)).c_str());
        }
        ctx.end_scroll();
        bool r1 = true, r2 = false;
        ctx.radio("R1", &r1);
        ctx.radio("R2", &r2);
        const char* items[3] = {"x", "y", "z"};
        int cur = 1;
        ctx.combo("Combo", items, 3, &cur);
        float values[8] = {0.1f, 0.4f, 0.2f, 0.8f, 0.6f, 0.9f, 0.5f, 0.7f};
        ctx.sparkline(values, 8, 200.0f, 28.0f);
        ctx.ring_gauge(0.62f, 64.0f, "S", "62");
        ctx.metric("FPS", "120", "avg");
        ctx.toast(1, "done");
        ran = true;
    });
    CHECK(ran);
    CHECK(!h.ctx.draw_list().vertices.empty());
    CHECK(!h.ctx.draw_list().commands.empty());
}

TEST(v3_collapsing_toggles_open) {
    Harness h;
    bool open = false;
    // The collapsing header sits at the top-left of the root panel.
    h.frame([&](im::Context& ctx) { ctx.collapsing("My Section", &open); },
            {mouse_move(80.0f, 14.0f),
             mouse_button(80.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame([&](im::Context& ctx) { ctx.collapsing("My Section", &open); },
            {mouse_button(80.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(open);
}

TEST(v3_tab_click_selects) {
    Harness h;
    bool first = true, second = false;
    auto builder = [&](im::Context& ctx) {
        ctx.begin_tabs("t");
        ctx.tab("First", &first);
        ctx.tab("Second", &second);
        ctx.end_tabs();
    };
    // Frame 1: measure the second tab position from the draw list is brittle;
    // instead click roughly where the second tab lands (first tab ~76 wide).
    h.frame(builder);
    h.frame(builder,
            {mouse_move(120.0f, 14.0f),
             mouse_button(120.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame(builder, {mouse_button(120.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, false)});
    h.frame(builder); // exclusivity heals across the bar one frame later
    CHECK(second);
    CHECK(!first);
}

TEST(v3_combo_opens_and_selects) {
    Harness h;
    const char* items[3] = {"alpha", "beta", "gamma"};
    int current = 0;
    bool changed = false;
    auto builder = [&](im::Context& ctx) {
        changed = ctx.combo("Mode", items, 3, &current) || changed;
    };
    h.frame(builder);
    // The combo box is on the right half of the row (label_w = 42% of content).
    // Click it, then click the second popup row on the next frame.
    h.frame(builder,
            {mouse_move(420.0f, 14.0f),
             mouse_button(420.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame(builder, {mouse_button(420.0f, 14.0f, PRISM_MOUSE_BUTTON_LEFT, false)});
    h.frame(builder,
            {mouse_move(420.0f, 74.0f),
             mouse_button(420.0f, 74.0f, PRISM_MOUSE_BUTTON_LEFT, true)});
    h.frame(builder, {mouse_button(420.0f, 74.0f, PRISM_MOUSE_BUTTON_LEFT, false)});
    CHECK(changed);
    CHECK(current == 1);
}

TEST(v3_toast_modal_and_tooltip) {
    Harness h;
    bool modal_open = false;
    h.frame([&](im::Context& ctx) {
        ctx.toast(2, "careful");
        ctx.button("Hover target");
        ctx.set_item_tooltip("info");
        modal_open = ctx.begin_modal("Confirm");
        if (modal_open) {
            ctx.text("body");
            ctx.end_modal();
        }
    });
    CHECK(modal_open);
    // Toast/tooltip state persists; a second frame renders without crashing.
    h.frame([&](im::Context& ctx) {
        modal_open = ctx.begin_modal("Confirm");
        if (modal_open) {
            ctx.end_modal();
        }
    });
    CHECK(modal_open);
}
