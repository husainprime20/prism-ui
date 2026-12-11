// engine/rendering/gpu_factory.cpp — Device factory + API fallback chain.
#include <memory>

#include "engine/core/log.h"
#include "engine/rendering/gpu_backend.h"

namespace prism::gpu {

std::unique_ptr<Device> create_device_gl(void* native_display, void* native_window,
                                         int width, int height);
std::unique_ptr<Device> create_device_vk(void* native_display, void* native_window,
                                         int width, int height);

std::unique_ptr<Device> create_device(Api api, void* native_display, void* native_window,
                                      int width, int height) {
    if (api != Api::OpenGL) {
        if (auto dev = create_device_vk(native_display, native_window, width, height)) {
            return dev;
        }
        if (api == Api::Vulkan) {
            PRISM_LOG_WARN("gpu: Vulkan requested but unavailable");
            return nullptr;
        }
    }
    return create_device_gl(native_display, native_window, width, height);
}

} // namespace prism::gpu
