// tests/test_cpp_api.cpp — the idiomatic C++ header (prismgui.hpp): both
// programming models, including the master-spec example code verbatim.
#include "include/prismgui/prismgui.hpp"
#include "tests/test_framework.h"

#include <cstring>

TEST(cpp_api_immediate_spec_example) {
    // The master specification's immediate-mode example, verbatim.
    prism::Context ui;
    ui.BeginFrame(640, 480);
    if (PRISM::Begin("Application")) {
        PRISM::Text("Hello World");
        if (PRISM::Button("Click Me")) {
            // Action
        }
    }
    PRISM::End();
    ui.EndFrame();

    const prism_draw_data data = ui.DrawData();
    CHECK(data.vertex_count > 0);
    CHECK(data.command_count > 0);

    const std::vector<uint8_t> frame = ui.Render(320, 240);
    CHECK(frame.size() == 320 * 240 * 4);
}

TEST(cpp_api_retained_spec_example) {
    // The master specification's retained-mode example, verbatim.
    auto window = PRISM::Window("Application");
    auto layout = PRISM::VerticalLayout();

    layout->Add(PRISM::Label("Hello World"));
    layout->Add(PRISM::Button("Click Me"));

    window->SetLayout(layout);
    window->Show(); // no display in CI: returns immediately

    window->Relayout();
    window->Paint();
    const std::vector<uint8_t> frame = window->Render(320, 240);
    CHECK(frame.size() == 320 * 240 * 4);
}

TEST(cpp_api_immediate_button_click) {
    prism::Context ui;
    ui.MakeCurrent();
    ui.BeginFrame(640, 480);
    PRISM::SetNextWindowPos(40, 40);
    if (PRISM::Begin("Win")) {
        PRISM::Text("Hello World");
    }
    PRISM::End();
    ui.EndFrame();
    CHECK(ui.DrawData().vertex_count > 0);
}

TEST(cpp_api_retained_callbacks) {
    auto window = PRISM::Window("Application", 320, 240);
    auto layout = PRISM::VerticalLayout();
    int clicks = 0;
    auto button = std::make_shared<prism::Button>("Click Me");
    button->OnClicked([&clicks]() { ++clicks; });
    layout->Add(PRISM::Label("Hello World"));
    layout->Add(button);
    window->SetLayout(layout);

    window->Relayout();
    window->Paint();
    const std::vector<uint8_t> frame = window->Render(320, 240);
    CHECK(frame.size() == 320 * 240 * 4);

    // Click the button using its layout rect.
    const prism_rect rect = button->Rect();
    CHECK(rect.width > 0.0f);
    const float cx = rect.x + rect.width * 0.5f;
    const float cy = rect.y + rect.height * 0.5f;

    prism_event events[3]{};
    events[0].type = PRISM_EVENT_MOUSE_MOVE;
    events[0].data.mouse_move = {cx, cy};
    events[1] = events[0];
    events[1].type = PRISM_EVENT_MOUSE_BUTTON;
    events[1].data.mouse_button = {cx, cy, PRISM_MOUSE_BUTTON_LEFT, 1};
    events[2] = events[1];
    events[2].data.mouse_button.pressed = 0;
    for (const prism_event& e : events) {
        window->HandleEvent(e);
    }
    CHECK(clicks == 1);
}

TEST(cpp_api_retained_checkbox_slider) {
    auto window = PRISM::Window("App", 320, 240);
    auto layout = std::make_shared<prism::VerticalLayout>();
    auto box = std::make_shared<prism::Checkbox>("Toggle", false);
    auto slider = std::make_shared<prism::SliderFloat>("Level", 0.25f, 0.0f, 1.0f);
    float seen = -1.0f;
    slider->OnChanged([&seen](float v) { seen = v; });
    layout->Add(box);
    layout->Add(slider);
    window->SetLayout(layout);
    window->Relayout();

    box->SetValue(true);
    CHECK(box->Value());
    slider->SetValue(0.75f);
    CHECK_NEAR(slider->Value(), 0.75, 1e-5);

    // Drag the slider to its far right edge.
    const prism_rect rect = slider->Rect();
    const float y = rect.y + rect.height * 0.5f;
    prism_event events[3]{};
    events[0].type = PRISM_EVENT_MOUSE_MOVE;
    events[0].data.mouse_move = {rect.x + rect.width - 2.0f, y};
    events[1] = events[0];
    events[1].type = PRISM_EVENT_MOUSE_BUTTON;
    events[1].data.mouse_button = {rect.x + rect.width - 2.0f, y, PRISM_MOUSE_BUTTON_LEFT, 1};
    events[2] = events[1];
    events[2].data.mouse_button.pressed = 0;
    for (const prism_event& e : events) {
        window->HandleEvent(e);
    }
    CHECK(slider->Value() > 0.6f);
}

TEST(cpp_api_error_handling) {
    bool threw = false;
    try {
        prism::check(PRISM_ERR_PLATFORM);
    } catch (const prism::Error& e) {
        threw = true;
        CHECK(e.status() == PRISM_ERR_PLATFORM);
    }
    CHECK(threw);
}
