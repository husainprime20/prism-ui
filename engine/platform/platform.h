// engine/platform/platform.h — OS window abstraction.
//
// Backends: "win32" (Windows), "x11" (Linux, loaded at runtime — no dev
// headers or link-time dependency), "headless" (everywhere: tests, servers,
// tooling).  All backends exchange prism_event PODs and present RGBA8
// frames, so the engine core and widgets are fully platform-independent.
#pragma once

#include <memory>

#include "include/prismgui/prismgui.h"

namespace prism::plat {

class PlatformWindow {
public:
    virtual ~PlatformWindow() = default;

    virtual bool should_close() const = 0;
    virtual void request_close() = 0;
    virtual uint32_t poll_events(prism_event* out, uint32_t max_events) = 0;
    virtual prism_status present(const uint8_t* rgba, uint32_t width, uint32_t height,
                                 uint32_t stride) = 0;
    virtual void size(float& out_width, float& out_height) const = 0;
    virtual const char* backend_name() const = 0;
    // Native handles for GPU backends (null for headless):
    //   Windows: both return HWND; X11: Display* and X11 Window.
    virtual void* native_display() const {
        return nullptr;
    }
    virtual void* native_window() const {
        return nullptr;
    }
    // Synthetic event injection ("headless" backend only).
    virtual prism_status push_event(const prism_event&) {
        return PRISM_ERR_UNSUPPORTED;
    }
};

// Creates a window on the requested backend ("auto", "win32", "x11",
// "headless").  Falls back to headless when the native backend cannot
// initialize (e.g. no display), logging the reason.
std::unique_ptr<PlatformWindow> create_window(const prism_window_config& config,
                                              prism_status* out_status);

} // namespace prism::plat
