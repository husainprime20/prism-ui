// engine/platform/window_headless.h — headless window backend.
//
// Used by tests, CI, servers and any environment without a display.  Events
// are injected with push_event(); presented frames are dropped (but counted)
// so application code runs unmodified.
#pragma once

#include <deque>
#include <string>

#include "engine/platform/platform.h"

namespace prism::plat {

class HeadlessWindow final : public PlatformWindow {
public:
    explicit HeadlessWindow(const prism_window_config& config);

    bool should_close() const override { return should_close_; }
    void request_close() override { should_close_ = true; }
    uint32_t poll_events(prism_event* out, uint32_t max_events) override;
    prism_status present(const uint8_t* rgba, uint32_t width, uint32_t height,
                         uint32_t stride) override;
    void size(float& out_width, float& out_height) const override;
    const char* backend_name() const override { return "headless"; }
    prism_status push_event(const prism_event& event) override;

    // Introspection for tests.
    uint64_t frame_count() const { return frame_count_; }
    uint32_t last_frame_width() const { return last_frame_width_; }
    uint32_t last_frame_height() const { return last_frame_height_; }

private:
    std::string title_;
    float width_ = 0.0f;
    float height_ = 0.0f;
    bool should_close_ = false;
    std::deque<prism_event> queue_;
    uint64_t frame_count_ = 0;
    uint32_t last_frame_width_ = 0;
    uint32_t last_frame_height_ = 0;
};

} // namespace prism::plat
