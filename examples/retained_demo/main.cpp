// examples/retained_demo/main.cpp — PRISMGUI retained-mode showcase.
//
// The retained API is inspired by Qt / PySide: widgets are objects arranged
// in layouts, with callbacks.  This example uses only the stable C ABI from
// C++ (include/prismgui/prismgui.h); the ergonomic C++ wrapper
// (prismgui.hpp) is demonstrated in other examples.

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "prismgui/prismgui.h"

namespace {

struct AppState {
    int clicks = 0;
    bool notifications = true;
    float opacity = 0.80f;
};

void on_button_clicked(prism_widget* widget, void* user) {
    (void)widget;
    static_cast<AppState*>(user)->clicks += 1;
}

void on_checkbox_changed(prism_widget* widget, void* user) {
    static_cast<AppState*>(user)->notifications = prism_checkbox_get_value(widget) != 0;
}

void on_slider_changed(prism_widget* widget, void* user) {
    static_cast<AppState*>(user)->opacity = prism_slider_get_value(widget);
}

} // namespace

int main(int argc, char** argv) {
    bool headless = false;
    std::string out_dir = "demo_out";
    int scale = 2;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--headless") {
            headless = true;
        } else if (arg == "--out" && i + 1 < argc) {
            out_dir = argv[++i];
        } else if (arg == "--scale" && i + 1 < argc) {
            scale = std::clamp(std::atoi(argv[++i]), 1, 4);
        }
    }

    AppState state;

    // Build the widget tree — Qt-style.
    prism_window* window = prism_window_create("Retained Demo", 420.0f, 340.0f);
    prism_layout* root = prism_vlayout_create();
    prism_layout_set_padding(root, 16.0f);
    prism_layout_set_spacing(root, 10.0f);

    prism_layout_add(root, prism_label_create("Application Settings"));
    prism_layout_add(root, prism_label_create("Shared engine, shared styling"));

    prism_widget* button = prism_button_create("Apply");
    prism_widget_set_callback(button, on_button_clicked, &state);
    prism_layout_add(root, button);

    prism_widget* checkbox = prism_checkbox_create("Enable notifications", 1);
    prism_widget_set_callback(checkbox, on_checkbox_changed, &state);
    prism_layout_add(root, checkbox);

    prism_widget* slider = prism_slider_float_create("Opacity", 0.8f, 0.0f, 1.0f);
    prism_widget_set_callback(slider, on_slider_changed, &state);
    prism_layout_add(root, slider);

    prism_layout_add(root, prism_label_create("Click Apply to commit changes"));
    prism_window_set_layout(window, root);

    const int width = 420 * scale, height = 340 * scale;
    std::vector<uint8_t> rgba(size_t(width) * height * 4);

    // Simulate one click on the "Apply" button (located through the ABI's
    // layout introspection) so the demo screenshot shows live state.
    prism_window_layout(window);
    const prism_rect button_rect = prism_widget_get_rect(button);
    {
        const float cx = button_rect.x + button_rect.width * 0.5f;
        const float cy = button_rect.y + button_rect.height * 0.5f;
        prism_event events[3]{};
        events[0].type = PRISM_EVENT_MOUSE_MOVE;
        events[0].data.mouse_move.x = cx;
        events[0].data.mouse_move.y = cy;
        events[1] = events[0];
        events[1].type = PRISM_EVENT_MOUSE_BUTTON;
        events[1].data.mouse_button.button = PRISM_MOUSE_BUTTON_LEFT;
        events[1].data.mouse_button.pressed = 1;
        events[2] = events[1];
        events[2].data.mouse_button.pressed = 0;
        for (const prism_event& e : events) {
            prism_window_handle_event(window, &e);
        }
    }

    prism_window_render_software(window, rgba.data(), uint32_t(width), uint32_t(height),
                                 uint32_t(width) * 4);

    // Downsample for AA'd output.
    const int ow = width / scale, oh = height / scale;
    std::vector<uint8_t> out(size_t(ow) * oh * 4, 0);
    for (int y = 0; y < oh; ++y) {
        for (int x = 0; x < ow; ++x) {
            uint32_t r = 0, g = 0, b = 0, a = 0;
            for (int dy = 0; dy < scale; ++dy) {
                for (int dx = 0; dx < scale; ++dx) {
                    const uint8_t* p =
                        rgba.data() + (size_t(y * scale + dy) * width + x * scale + dx) * 4;
                    r += p[0]; g += p[1]; b += p[2]; a += p[3];
                }
            }
            const uint32_t n = uint32_t(scale * scale);
            uint8_t* o = out.data() + (size_t(y) * ow + x) * 4;
            o[0] = uint8_t(r / n); o[1] = uint8_t(g / n);
            o[2] = uint8_t(b / n); o[3] = uint8_t(a / n);
        }
    }

    char path[512];
    std::snprintf(path, sizeof(path), "%s/retained_frame.png", out_dir.c_str());
    if (headless) {
        std::string command = "mkdir -p " + out_dir;
        std::system(command.c_str());
        if (prism_write_png(path, out.data(), uint32_t(ow), uint32_t(oh),
                            uint32_t(ow) * 4) == PRISM_OK) {
            std::printf("wrote %s (%dx%d)\n", path, ow, oh);
        }
    }

    std::printf("retained demo state: clicks=%d notifications=%s opacity=%.2f\n",
                state.clicks, state.notifications ? "on" : "off", state.opacity);

    prism_window_destroy(window);
    return 0;
}
