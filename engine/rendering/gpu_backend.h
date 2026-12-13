// engine/rendering/gpu_backend.h — GPU rendering device interface.
//
// A Device consumes the engine's backend-neutral display list (DrawList)
// plus the font atlas and presents into a native window created by the
// platform layer.  Implementations: OpenGL 3.3 (gpu_gl.cpp) and Vulkan
// (gpu_vk.cpp).  The software rasterizer remains the reference path and
// the CI fallback.
#pragma once

#include <cstdint>
#include <memory>

#include "engine/core/types.h"
#include "engine/rendering/draw_list.h"

namespace prism::gpu {

enum class Api : int {
    Auto = 0,   // platform-preferred chain (Windows: DX11 -> Vulkan -> OpenGL)
    OpenGL = 1,
    Vulkan = 2,
    DirectX11 = 3, // Windows-only
};

struct AtlasTexture {
    const uint8_t* rgba = nullptr;
    int width = 0;
    int height = 0;
};

class Device {
public:
    virtual ~Device() = default;

    virtual const char* name() const = 0;
    virtual bool resize(int width, int height) = 0;

    // Renders the display list into the backbuffer.  Vertex positions are
    // in logical pixels; `scale` maps them to backbuffer pixels.
    virtual bool render(const r::DrawList& list, const AtlasTexture& atlas,
                        float scale, Color clear_color) = 0;

    // Presents the backbuffer to the window surface.
    virtual bool present() = 0;
};

// Creates a device for a native window.
//   native_display: HWND (Windows) / Display* (X11)
//   native_window:  HWND (Windows) / X11 Window (as pointer-sized int)
// Returns nullptr when the requested API is unavailable.
std::unique_ptr<Device> create_device(Api api, void* native_display,
                                      void* native_window, int width, int height);

} // namespace prism::gpu
