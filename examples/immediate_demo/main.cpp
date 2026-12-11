// examples/immediate_demo/main.cpp — PRISMGUI immediate-mode showcase.
//
// Build & run:
//   ./immediate_demo                     # native window (Win32 / X11)
//   ./immediate_demo --headless          # render frames to ./demo_out/*.png
//   ./immediate_demo --headless --theme light --scale 2
//
// The same code drives both modes: the platform layer and the CPU renderer
// are fully interchangeable.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "prismgui/prismgui.h"

namespace {

struct Options {
    bool headless = false;
    int frames = 3;
    int scale = 2; // supersampling factor for PNG output
    std::string theme = "dark";
    std::string out_dir = "demo_out";
    std::string backend = "auto";
};

Options parse_options(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--frames" && i + 1 < argc) {
            options.frames = std::max(1, std::atoi(argv[++i]));
        } else if (arg == "--scale" && i + 1 < argc) {
            options.scale = std::clamp(std::atoi(argv[++i]), 1, 4);
        } else if (arg == "--theme" && i + 1 < argc) {
            options.theme = argv[++i];
        } else if (arg == "--out" && i + 1 < argc) {
            options.out_dir = argv[++i];
        } else if (arg == "--backend" && i + 1 < argc) {
            options.backend = argv[++i];
        } else if (arg == "--help") {
            std::printf(
                "usage: immediate_demo [--headless] [--frames N] [--scale N]\n"
                "                      [--theme dark|light] [--out DIR]\n"
                "                      [--backend auto|x11|win32|headless]\n");
            std::exit(0);
        }
    }
    return options;
}

// Box-downsamples an RGBA8 frame by an integer factor (2x/3x/4x AA).
std::vector<uint8_t> downsample(const std::vector<uint8_t>& src, int w, int h, int factor) {
    if (factor <= 1) {
        return src;
    }
    const int ow = w / factor, oh = h / factor;
    std::vector<uint8_t> out(size_t(ow) * oh * 4, 0);
    for (int y = 0; y < oh; ++y) {
        for (int x = 0; x < ow; ++x) {
            uint32_t r = 0, g = 0, b = 0, a = 0;
            for (int dy = 0; dy < factor; ++dy) {
                for (int dx = 0; dx < factor; ++dx) {
                    const uint8_t* p =
                        src.data() + (size_t(y * factor + dy) * w + x * factor + dx) * 4;
                    r += p[0];
                    g += p[1];
                    b += p[2];
                    a += p[3];
                }
            }
            const uint32_t n = uint32_t(factor * factor);
            uint8_t* o = out.data() + (size_t(y) * ow + x) * 4;
            o[0] = uint8_t(r / n);
            o[1] = uint8_t(g / n);
            o[2] = uint8_t(b / n);
            o[3] = uint8_t(a / n);
        }
    }
    return out;
}

// The demo UI.  Returns any status text the panels should show.
void build_ui(prism_context* ctx, double time) {
    static int click_count = 0;
    static int32_t feature_enabled = 1;
    static float volume = 0.62f;
    static float speed = 1.25f;
    static char username[64] = "ada@prismgui.dev";

    prism_set_next_window_pos(ctx, 48.0f, 40.0f);
    if (prism_begin_panel(ctx, "Control Panel")) {
        prism_text(ctx, "PRISMGUI immediate-mode demo");
        prism_text_colored(ctx, prism_color_rgba8(150, 160, 180, 255),
                           "One engine - every language");
        prism_separator(ctx);

        if (prism_button(ctx, "Click Me")) {
            ++click_count;
        }
        prism_same_line(ctx, -1.0f);
        char label[64];
        std::snprintf(label, sizeof(label), "Reset##reset");
        if (prism_button(ctx, label)) {
            click_count = 0;
        }

        char counter[80];
        std::snprintf(counter, sizeof(counter), "Button clicks: %d", click_count);
        prism_text(ctx, counter);

        prism_checkbox(ctx, "Enable features", &feature_enabled);
        if (feature_enabled) {
            prism_slider_float(ctx, "Volume", &volume, 0.0f, 1.0f, "%.2f");
            prism_slider_float(ctx, "Speed", &speed, 0.0f, 5.0f, "%.1f x");
            prism_input_text(ctx, "Username", username, sizeof(username));
            prism_progress_bar(ctx, volume, 0.0f, "volume");
        }

        prism_separator(ctx);
        prism_text_colored(ctx, prism_color_rgba8(255, 196, 0, 255),
                           "Drag this panel by its title bar!");
    }
    prism_end_panel(ctx);

    prism_set_next_window_pos(ctx, 560.0f, 96.0f);
    if (prism_begin_panel(ctx, "Statistics")) {
        const float wave = 0.5f + 0.5f * float(std::sin(time * 1.2));
        prism_text(ctx, "Realtime values");
        prism_progress_bar(ctx, wave, 0.0f, "signal");
        prism_progress_bar(ctx, speed / 5.0f, 0.0f, "speed");
        prism_separator(ctx);

        char stats[128];
        std::snprintf(stats, sizeof(stats), "user: %s", username);
        prism_text(ctx, stats);
        std::snprintf(stats, sizeof(stats), "volume: %.2f", volume);
        prism_text(ctx, stats);
        std::snprintf(stats, sizeof(stats), "features: %s",
                      feature_enabled ? "enabled" : "disabled");
        prism_text_colored(ctx, feature_enabled ? prism_color_rgba8(120, 220, 130, 255)
                                                : prism_color_rgba8(230, 120, 120, 255),
                           stats);
    }
    prism_end_panel(ctx);
}

} // namespace

int main(int argc, char** argv) {
    const Options options = parse_options(argc, argv);

    prism_config config{};
    config.struct_size = sizeof(config);
    config.theme_name = options.theme.c_str();
    config.dpi_scale = float(options.scale);
    prism_context* ctx = nullptr;
    if (prism_create(&config, &ctx) != PRISM_OK) {
        std::fprintf(stderr, "failed to create PRISMGUI context\n");
        return 1;
    }

    const int base_width = 960, base_height = 600;

    // ---------------------------------------------------------- headless --
    if (options.headless) {
        const int w = base_width * options.scale, h = base_height * options.scale;
        std::vector<uint8_t> rgba(size_t(w) * h * 4);
        std::string command = "mkdir -p " + options.out_dir;
        if (std::system(command.c_str()) != 0) {
            std::fprintf(stderr, "warning: could not create %s\n", options.out_dir.c_str());
        }

        // Scripted interaction: click the "Click Me" button once so the
        // counter is non-zero in the saved screenshots.  All event
        // coordinates are logical pixels.
        bool scripted_click = false;
        for (int frame = 0; frame < options.frames; ++frame) {
            prism_frame_params params{};
            params.struct_size = sizeof(params);
            params.display_width = float(base_width);   // logical units
            params.display_height = float(base_height);
            params.dpi_scale = float(options.scale);
            params.time_seconds = double(frame) / 60.0;
            prism_begin_frame(ctx, &params);

            if (!scripted_click && frame == 1) {
                // Hover + press on "Click Me" (its rect is stable across frames).
                prism_event move{};
                move.type = PRISM_EVENT_MOUSE_MOVE;
                move.data.mouse_move.x = 108.0f;
                move.data.mouse_move.y = 163.0f;
                prism_push_event(ctx, &move);
                prism_event down{};
                down.type = PRISM_EVENT_MOUSE_BUTTON;
                down.data.mouse_button.x = move.data.mouse_move.x;
                down.data.mouse_button.y = move.data.mouse_move.y;
                down.data.mouse_button.button = PRISM_MOUSE_BUTTON_LEFT;
                down.data.mouse_button.pressed = 1;
                prism_push_event(ctx, &down);
            } else if (!scripted_click && frame == 2) {
                prism_event up{};
                up.type = PRISM_EVENT_MOUSE_BUTTON;
                up.data.mouse_button.x = 108.0f;
                up.data.mouse_button.y = 163.0f;
                up.data.mouse_button.button = PRISM_MOUSE_BUTTON_LEFT;
                up.data.mouse_button.pressed = 0;
                prism_push_event(ctx, &up);
                scripted_click = true;
            }

            build_ui(ctx, params.time_seconds);
            prism_end_frame(ctx);
            prism_render_software(ctx, rgba.data(), uint32_t(w), uint32_t(h),
                                  uint32_t(w) * 4);

            const std::vector<uint8_t> out = downsample(rgba, w, h, options.scale);
            const int ow = w / options.scale, oh = h / options.scale;
            char path[512];
            std::snprintf(path, sizeof(path), "%s/immediate_frame_%02d.png",
                          options.out_dir.c_str(), frame);
            if (prism_write_png(path, out.data(), uint32_t(ow), uint32_t(oh),
                                uint32_t(ow) * 4) != PRISM_OK) {
                std::fprintf(stderr, "failed to write %s\n", path);
                prism_destroy(ctx);
                return 1;
            }
            std::printf("wrote %s (%dx%d)\n", path, ow, oh);
        }
        prism_destroy(ctx);
        return 0;
    }

    // ------------------------------------------------------- native loop --
    prism_window_config window_config{};
    window_config.struct_size = sizeof(window_config);
    window_config.title = "PRISMGUI — immediate-mode demo";
    window_config.width = uint32_t(base_width);
    window_config.height = uint32_t(base_height);
    window_config.resizable = 1;
    window_config.high_dpi = 1;
    window_config.backend = options.backend.c_str();

    prism_platform_window* window = nullptr;
    if (prism_platform_window_create(&window_config, &window) != PRISM_OK) {
        std::fprintf(stderr, "failed to create platform window\n");
        prism_destroy(ctx);
        return 1;
    }

    // Without a native display the factory falls back to headless — run the
    // scripted mode instead of an invisible event loop.
    if (std::strcmp(prism_platform_window_backend(window), "headless") == 0) {
        std::printf("no display available; use --headless to render PNG frames\n");
        prism_platform_window_destroy(window);
        prism_destroy(ctx);
        return 0;
    }

    std::vector<uint8_t> rgba(size_t(base_width) * base_height * 4);
    double start = 0.0;
    while (!prism_platform_window_should_close(window)) {
        float window_w = 0.0f, window_h = 0.0f;
        prism_platform_window_get_size(window, &window_w, &window_h);
        const int w = std::max(1, int(window_w)), h = std::max(1, int(window_h));
        if (rgba.size() != size_t(w) * h * 4) {
            rgba.assign(size_t(w) * h * 4, 0);
        }

        prism_event events[64];
        const uint32_t event_count =
            prism_platform_window_poll_events(window, events, 64);

        prism_frame_params params{};
        params.struct_size = sizeof(params);
        params.display_width = float(w);
        params.display_height = float(h);
        params.dpi_scale = 1.0f;
        params.time_seconds = start;
        prism_begin_frame(ctx, &params);
        for (uint32_t i = 0; i < event_count; ++i) {
            if (events[i].type == PRISM_EVENT_WINDOW_CLOSE) {
                prism_platform_window_request_close(window);
            }
            prism_push_event(ctx, &events[i]);
        }
        build_ui(ctx, params.time_seconds);
        prism_end_frame(ctx);

        prism_render_software(ctx, rgba.data(), uint32_t(w), uint32_t(h), uint32_t(w) * 4);
        prism_platform_window_present(window, rgba.data(), uint32_t(w), uint32_t(h),
                                      uint32_t(w) * 4);
        start += 1.0 / 60.0;
    }

    prism_platform_window_destroy(window);
    prism_destroy(ctx);
    return 0;
}
