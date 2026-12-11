/* examples/c_demo/main.c — PRISMGUI from pure C.
 *
 * Shows the stable C ABI used from a C11 program with no C++ at the call
 * site: context, immediate-mode widgets, CPU rendering, PNG output.
 *
 *   ./c_demo [--headless]
 */
#include <prismgui/prismgui.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char** argv) {
    int headless = 0;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--headless") == 0) {
            headless = 1;
        }
    }
    (void)headless;

    prism_config config;
    memset(&config, 0, sizeof(config));
    config.struct_size = (uint32_t)sizeof(config);
    config.theme_name = "dark";

    prism_context* ctx = NULL;
    if (prism_create(&config, &ctx) != PRISM_OK) {
        fprintf(stderr, "prism_create failed\n");
        return 1;
    }

    const int width = 640, height = 400;
    unsigned char* rgba = (unsigned char*)malloc((size_t)width * height * 4);
    if (!rgba) {
        prism_destroy(ctx);
        return 1;
    }

    int clicks = 0;
    int enabled = 1;
    float gain = 0.5f;

    /* Render a few frames; the widget state evolves across them. */
    for (int frame = 0; frame < 3; ++frame) {
        prism_frame_params params;
        memset(&params, 0, sizeof(params));
        params.struct_size = (uint32_t)sizeof(params);
        params.display_width = (float)width;
        params.display_height = (float)height;
        params.dpi_scale = 1.0f;
        params.time_seconds = frame / 60.0;
        prism_begin_frame(ctx, &params);

        prism_set_next_window_pos(ctx, 40.0f, 40.0f);
        if (prism_begin_panel(ctx, "Application")) {
            prism_text(ctx, "Hello World");
            if (prism_button(ctx, "Click Me")) {
                ++clicks;
            }
            prism_checkbox(ctx, "Enable", &enabled);
            prism_slider_float(ctx, "Gain", &gain, 0.0f, 1.0f, "%.2f");
            prism_progress_bar(ctx, gain, 0.0f, NULL);
            prism_end_panel(ctx);
        }
        prism_end_frame(ctx);

        prism_render_software(ctx, rgba, (uint32_t)width, (uint32_t)height,
                              (uint32_t)width * 4);
    }

    if (prism_write_png("c_demo_frame.png", rgba, (uint32_t)width, (uint32_t)height,
                        (uint32_t)width * 4) == PRISM_OK) {
        printf("wrote c_demo_frame.png\n");
    }
    printf("state: clicks=%d enabled=%d gain=%.2f\n", clicks, enabled, gain);

    free(rgba);
    prism_destroy(ctx);
    return 0;
}
