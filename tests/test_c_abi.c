/* tests/test_c_abi.c — exercises the public C ABI from pure C11.
 *
 * This file is compiled with a C compiler (not C++), proving the header is
 * valid C and the ABI is consumable without any C++ at the call site.
 */
#include "include/prismgui/prismgui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures = 0;

static void check(int ok, const char* expr, int line) {
    if (!ok) {
        ++failures;
        fprintf(stderr, "  FAIL test_c_abi.c:%d  %s\n", line, expr);
    }
}

#define CHECK(expr) check((expr) ? 1 : 0, #expr, __LINE__)

static prism_event make_move(float x, float y) {
    prism_event e;
    memset(&e, 0, sizeof(e));
    e.type = PRISM_EVENT_MOUSE_MOVE;
    e.data.mouse_move.x = x;
    e.data.mouse_move.y = y;
    return e;
}

static prism_event make_button(float x, float y, int pressed) {
    prism_event e;
    memset(&e, 0, sizeof(e));
    e.type = PRISM_EVENT_MOUSE_BUTTON;
    e.data.mouse_button.x = x;
    e.data.mouse_button.y = y;
    e.data.mouse_button.button = PRISM_MOUSE_BUTTON_LEFT;
    e.data.mouse_button.pressed = pressed;
    return e;
}

static void test_immediate_api(void) {
    prism_config config;
    memset(&config, 0, sizeof(config));
    config.struct_size = (uint32_t)sizeof(config);
    config.font_path = NULL;
    config.font_size = 0.0f;
    config.theme_name = "dark";

    prism_context* ctx = NULL;
    CHECK(prism_create(&config, &ctx) == PRISM_OK);
    CHECK(ctx != NULL);

    prism_frame_params params;
    memset(&params, 0, sizeof(params));
    params.struct_size = (uint32_t)sizeof(params);
    params.display_width = 800.0f;
    params.display_height = 600.0f;
    params.dpi_scale = 1.0f;

    int32_t checked = 0;
    float volume = 0.25f;
    char name[64] = "";
    int clicked = 0;

    /* Frame 1: build the UI and capture the button rect. */
    prism_begin_frame(ctx, &params);
    CHECK(prism_begin_panel(ctx, "C ABI Demo") == 1);
    prism_text(ctx, "Hello from pure C");
    prism_text_colored(ctx, prism_color_rgba8(255, 200, 0, 255), "colored text");
    clicked = prism_button(ctx, "Click Me");
    CHECK(clicked == 0);
    prism_rect button_rect = prism_get_item_rect(ctx);
    CHECK(button_rect.width > 0.0f);
    prism_checkbox(ctx, "Enable", &checked);
    prism_separator(ctx);
    prism_slider_float(ctx, "Volume", &volume, 0.0f, 1.0f, "%.2f");
    prism_input_text(ctx, "Name", name, sizeof(name));
    prism_progress_bar(ctx, 0.5f, 0.0f, "50%");
    prism_end_panel(ctx);
    prism_end_frame(ctx);

    /* Draw data must contain geometry. */
    prism_draw_data draw_data;
    memset(&draw_data, 0, sizeof(draw_data));
    prism_get_draw_data(ctx, &draw_data);
    CHECK(draw_data.vertex_count > 0);
    CHECK(draw_data.index_count > 0);
    CHECK(draw_data.command_count > 0);
    CHECK(draw_data.vertices != NULL);

    /* Frame 2+3: click the button using injected events. */
    {
        float cx = button_rect.x + button_rect.width * 0.5f;
        float cy = button_rect.y + button_rect.height * 0.5f;

        prism_begin_frame(ctx, &params);
        prism_event move = make_move(cx, cy);
        prism_event down = make_button(cx, cy, 1);
        prism_push_event(ctx, &move);
        prism_push_event(ctx, &down);
        CHECK(prism_begin_panel(ctx, "C ABI Demo") == 1);
        prism_text(ctx, "Hello from pure C");
        prism_text_colored(ctx, prism_color_rgba8(255, 200, 0, 255), "colored text");
        clicked = prism_button(ctx, "Click Me");
        prism_end_panel(ctx);
        prism_end_frame(ctx);
        CHECK(clicked == 0);

        prism_begin_frame(ctx, &params);
        prism_event up = make_button(cx, cy, 0);
        prism_push_event(ctx, &up);
        CHECK(prism_begin_panel(ctx, "C ABI Demo") == 1);
        prism_text(ctx, "Hello from pure C");
        prism_text_colored(ctx, prism_color_rgba8(255, 200, 0, 255), "colored text");
        clicked = prism_button(ctx, "Click Me");
        prism_end_panel(ctx);
        prism_end_frame(ctx);
        CHECK(clicked == 1);
    }

    /* Software render + PNG output. */
    {
        const uint32_t w = 400, h = 300;
        unsigned char* rgba = (unsigned char*)malloc((size_t)w * h * 4);
        CHECK(rgba != NULL);
        if (rgba) {
            CHECK(prism_render_software(ctx, rgba, w, h, w * 4) == PRISM_OK);
            CHECK(prism_write_png("c_abi_test_frame.png", rgba, w, h, w * 4) == PRISM_OK);
            free(rgba);
            remove("c_abi_test_frame.png");
        }
    }

    /* Mouse queries. */
    {
        prism_begin_frame(ctx, &params);
        prism_event move = make_move(123.0f, 45.0f);
        prism_push_event(ctx, &move);
        prism_vec2 pos = prism_get_mouse_pos(ctx);
        CHECK(pos.x == 123.0f && pos.y == 45.0f);
        prism_end_frame(ctx);
    }

    prism_destroy(ctx);
}

static void button_callback(prism_widget* widget, void* user) {
    (void)widget;
    *(int*)user += 1;
}

static void test_retained_api(void) {
    prism_window* window = prism_window_create("Retained C", 320.0f, 240.0f);
    CHECK(window != NULL);

    prism_layout* layout = prism_vlayout_create();
    CHECK(layout != NULL);
    prism_layout_set_padding(layout, 12.0f);
    prism_layout_set_spacing(layout, 6.0f);

    prism_widget* label = prism_label_create("Hello retained world");
    prism_widget* button = prism_button_create("Press");
    prism_widget* checkbox = prism_checkbox_create("Toggle", 0);
    prism_widget* slider = prism_slider_float_create("Level", 0.5f, 0.0f, 1.0f);
    CHECK(label && button && checkbox && slider);

    int fired = 0;
    prism_widget_set_callback(button, button_callback, &fired);

    CHECK(prism_layout_add(layout, label) == PRISM_OK);
    CHECK(prism_layout_add(layout, button) == PRISM_OK);
    CHECK(prism_layout_add(layout, checkbox) == PRISM_OK);
    CHECK(prism_layout_add(layout, slider) == PRISM_OK);
    CHECK(prism_window_set_layout(window, layout) == PRISM_OK);

    CHECK(prism_window_layout(window) == PRISM_OK);
    CHECK(prism_window_paint(window) == PRISM_OK);

    prism_draw_data draw_data;
    memset(&draw_data, 0, sizeof(draw_data));
    prism_window_get_draw_data(window, &draw_data);
    CHECK(draw_data.vertex_count > 0);
    CHECK(draw_data.command_count > 0);

    /* Click exactly on the button using layout introspection. */
    {
        prism_rect br = prism_widget_get_rect(button);
        CHECK(br.width > 0.0f && br.height > 0.0f);
        float cx = br.x + br.width * 0.5f;
        float cy = br.y + br.height * 0.5f;
        prism_event move = make_move(cx, cy);
        prism_event down = make_button(cx, cy, 1);
        prism_event up = make_button(cx, cy, 0);
        prism_window_handle_event(window, &move);
        prism_window_handle_event(window, &down);
        prism_window_handle_event(window, &up);
        CHECK(fired == 1);
    }

    prism_checkbox_set_value(checkbox, 1);
    CHECK(prism_checkbox_get_value(checkbox) == 1);
    prism_slider_set_value(slider, 0.75f);
    CHECK(prism_slider_get_value(slider) > 0.74f);

    {
        unsigned char* rgba = (unsigned char*)malloc(320 * 240 * 4);
        CHECK(rgba != NULL);
        if (rgba) {
            CHECK(prism_window_render_software(window, rgba, 320, 240, 320 * 4) == PRISM_OK);
            free(rgba);
        }
    }

    prism_window_destroy(window);
}

static void test_platform_api(void) {
    prism_window_config config;
    memset(&config, 0, sizeof(config));
    config.struct_size = (uint32_t)sizeof(config);
    config.title = "C Platform Test";
    config.width = 320;
    config.height = 240;
    config.resizable = 1;
    config.high_dpi = 0;
    config.backend = "headless";

    prism_platform_window* window = NULL;
    CHECK(prism_platform_window_create(&config, &window) == PRISM_OK);
    CHECK(window != NULL);
    CHECK(strcmp(prism_platform_window_backend(window), "headless") == 0);
    CHECK(prism_platform_window_should_close(window) == 0);

    prism_event move = make_move(5.0f, 6.0f);
    CHECK(prism_platform_window_push_event(window, &move) == PRISM_OK);
    prism_event out[4];
    uint32_t count = prism_platform_window_poll_events(window, out, 4);
    CHECK(count == 1);
    CHECK(out[0].type == PRISM_EVENT_MOUSE_MOVE);

    unsigned char frame[8 * 8 * 4];
    memset(frame, 0, sizeof(frame));
    CHECK(prism_platform_window_present(window, frame, 8, 8, 32) == PRISM_OK);

    float w = 0.0f, h = 0.0f;
    prism_platform_window_get_size(window, &w, &h);
    CHECK(w == 320.0f && h == 240.0f);

    prism_platform_window_request_close(window);
    CHECK(prism_platform_window_should_close(window) == 1);
    prism_platform_window_destroy(window);
}

static void test_misc_api(void) {
    CHECK(prism_abi_version() == PRISM_ABI_VERSION);
    CHECK(strcmp(prism_version_string(), "0.1.0") == 0);
    CHECK(strcmp(prism_status_string(PRISM_ERR_IO), "PRISM_ERR_IO") == 0);

    prism_color c = prism_color_rgba8(1, 2, 3, 4);
    uint32_t packed = prism_color_to_rgba8(c);
    CHECK(((packed >> 24) & 0xFFu) == 1u);
    CHECK((packed & 0xFFu) == 4u);

    /* Null-safety of the API surface. */
    CHECK(prism_button(NULL, "x") == 0);
    prism_destroy(NULL);
    prism_window_destroy(NULL);
    prism_platform_window_destroy(NULL);
}

int main(void) {
    printf("[ RUN  ] c_abi_immediate\n");
    test_immediate_api();
    printf("[ RUN  ] c_abi_retained\n");
    test_retained_api();
    printf("[ RUN  ] c_abi_platform\n");
    test_platform_api();
    printf("[ RUN  ] c_abi_misc\n");
    test_misc_api();
    printf("\nc_abi tests: %d failed checks\n", failures);
    return failures == 0 ? 0 : 1;
}
