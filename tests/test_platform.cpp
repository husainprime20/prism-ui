// tests/test_platform.cpp — headless window backend + factory fallbacks.
#include "engine/platform/platform.h"
#include "engine/platform/window_headless.h"
#include "engine/rendering/gpu_backend.h"
#include "tests/test_framework.h"

#include <cstring>

using namespace prism;

namespace {

prism_window_config make_config(const char* backend) {
    prism_window_config config{};
    config.struct_size = sizeof(config);
    config.title = "Test Window";
    config.width = 320;
    config.height = 240;
    config.resizable = 1;
    config.high_dpi = 0;
    config.backend = backend;
    return config;
}

} // namespace

TEST(headless_window_roundtrip) {
    const prism_window_config config = make_config("headless");
    prism_status status = PRISM_OK;
    auto window = plat::create_window(config, &status);
    CHECK(window != nullptr);
    CHECK(status == PRISM_OK);
    CHECK(std::strcmp(window->backend_name(), "headless") == 0);
    CHECK(!window->should_close());

    float w = 0, h = 0;
    window->size(w, h);
    CHECK(w == 320.0f && h == 240.0f);

    // Injected events come back through poll_events in order.
    prism_event move{};
    move.type = PRISM_EVENT_MOUSE_MOVE;
    move.data.mouse_move.x = 10.0f;
    move.data.mouse_move.y = 20.0f;
    CHECK(window->push_event(move) == PRISM_OK);

    prism_event close{};
    close.type = PRISM_EVENT_WINDOW_CLOSE;
    CHECK(window->push_event(close) == PRISM_OK);

    prism_event out[8];
    const uint32_t count = window->poll_events(out, 8);
    CHECK(count == 2);
    CHECK(out[0].type == PRISM_EVENT_MOUSE_MOVE);
    CHECK(out[0].data.mouse_move.x == 10.0f);
    CHECK(out[1].type == PRISM_EVENT_WINDOW_CLOSE);
    CHECK(window->should_close());

    // Presenting frames is counted.
    uint8_t frame[4 * 4 * 4] = {0};
    CHECK(window->present(frame, 4, 4, 16) == PRISM_OK);
    auto* headless = static_cast<plat::HeadlessWindow*>(window.get());
    CHECK(headless->frame_count() == 1);
    CHECK(headless->last_frame_width() == 4);
}

TEST(headless_resize_event_updates_size) {
    const prism_window_config config = make_config("headless");
    auto window = plat::create_window(config, nullptr);
    prism_event resize{};
    resize.type = PRISM_EVENT_WINDOW_RESIZE;
    resize.data.resize.width = 800.0f;
    resize.data.resize.height = 600.0f;
    window->push_event(resize);
    float w = 0, h = 0;
    window->size(w, h);
    CHECK(w == 800.0f && h == 600.0f);
}

TEST(factory_unknown_backend_fails) {
    const prism_window_config config = make_config("does-not-exist");
    prism_status status = PRISM_OK;
    auto window = plat::create_window(config, &status);
    CHECK(window == nullptr);
    CHECK(status == PRISM_ERR_NOT_FOUND);
}

TEST(factory_auto_falls_back_or_uses_native) {
    // "auto" must always produce a working window: native when possible,
    // headless otherwise (e.g. in CI without a display).
    const prism_window_config config = make_config("auto");
    prism_status status = PRISM_ERR_STATE;
    auto window = plat::create_window(config, &status);
    CHECK(window != nullptr);
    CHECK(status == PRISM_OK);
    const char* name = window->backend_name();
    CHECK(std::strcmp(name, "headless") == 0 || std::strcmp(name, "x11") == 0 ||
          std::strcmp(name, "win32") == 0);
}

TEST(gpu_device_fails_gracefully_without_native_window) {
    // Headless windows expose no native handles: every GPU API must decline
    // cleanly (nullptr) so callers fall back to the software rasterizer.
    prism_window_config config{};
    config.struct_size = sizeof(config);
    config.title = "gpu-test";
    config.width = 64;
    config.height = 64;
    config.backend = "headless";
    prism_status status = PRISM_ERR_STATE;
    auto window = plat::create_window(config, &status);
    CHECK(window != nullptr);
    CHECK(window->native_display() == nullptr);
    CHECK(window->native_window() == nullptr);
    for (gpu::Api api : {gpu::Api::Auto, gpu::Api::OpenGL, gpu::Api::Vulkan}) {
        auto dev = gpu::create_device(api, window->native_display(),
                                      window->native_window(), 64, 64);
        CHECK(dev == nullptr);
    }
}
