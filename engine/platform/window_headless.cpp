// engine/platform/window_headless.cpp
#include "engine/platform/window_headless.h"

#include <algorithm>
#include <cstring>

namespace prism::plat {

HeadlessWindow::HeadlessWindow(const prism_window_config& config)
    : title_(config.title ? config.title : "PRISMGUI"),
      width_(float(config.width)), height_(float(config.height)) {
    if (width_ <= 0.0f) {
        width_ = 1280.0f;
    }
    if (height_ <= 0.0f) {
        height_ = 800.0f;
    }
}

uint32_t HeadlessWindow::poll_events(prism_event* out, uint32_t max_events) {
    uint32_t count = 0;
    while (count < max_events && !queue_.empty()) {
        if (out) {
            out[count] = queue_.front();
        }
        queue_.pop_front();
        ++count;
    }
    return count;
}

prism_status HeadlessWindow::present(const uint8_t*, uint32_t width, uint32_t height,
                                     uint32_t) {
    ++frame_count_;
    last_frame_width_ = width;
    last_frame_height_ = height;
    return PRISM_OK;
}

void HeadlessWindow::size(float& out_width, float& out_height) const {
    out_width = width_;
    out_height = height_;
}

prism_status HeadlessWindow::push_event(const prism_event& event) {
    if (event.type == PRISM_EVENT_WINDOW_CLOSE) {
        should_close_ = true;
    } else if (event.type == PRISM_EVENT_WINDOW_RESIZE) {
        width_ = event.data.resize.width;
        height_ = event.data.resize.height;
    }
    queue_.push_back(event);
    return PRISM_OK;
}

} // namespace prism::plat
