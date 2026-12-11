// engine/platform/platform.cpp — backend selection and fallbacks.
#include "engine/platform/platform.h"

#include <cstring>

#include "engine/core/log.h"
#include "engine/platform/window_headless.h"

namespace prism::plat {

#if defined(__linux__)
std::unique_ptr<PlatformWindow> create_x11_window(const prism_window_config& config);
#endif
#if defined(_WIN32)
std::unique_ptr<PlatformWindow> create_win32_window(const prism_window_config& config);
#endif

std::unique_ptr<PlatformWindow> create_window(const prism_window_config& config,
                                              prism_status* out_status) {
    const char* backend = config.backend ? config.backend : "auto";
    const bool explicit_choice = std::strcmp(backend, "auto") != 0;

    if (std::strcmp(backend, "headless") == 0) {
        if (out_status) {
            *out_status = PRISM_OK;
        }
        return std::make_unique<HeadlessWindow>(config);
    }

    if (std::strcmp(backend, "auto") == 0 || std::strcmp(backend, "win32") == 0 ||
        std::strcmp(backend, "x11") == 0) {
#if defined(_WIN32)
        if (std::strcmp(backend, "auto") == 0 || std::strcmp(backend, "win32") == 0) {
            if (auto window = create_win32_window(config)) {
                if (out_status) {
                    *out_status = PRISM_OK;
                }
                return window;
            }
            if (explicit_choice) {
                if (out_status) {
                    *out_status = PRISM_ERR_PLATFORM;
                }
                return nullptr;
            }
        }
#endif
#if defined(__linux__)
        if (std::strcmp(backend, "auto") == 0 || std::strcmp(backend, "x11") == 0) {
            if (auto window = create_x11_window(config)) {
                if (out_status) {
                    *out_status = PRISM_OK;
                }
                return window;
            }
            if (explicit_choice) {
                if (out_status) {
                    *out_status = PRISM_ERR_PLATFORM;
                }
                return nullptr;
            }
        }
#endif
        if (explicit_choice) {
            PRISM_LOG_ERROR("platform: backend '%s' not available on this build", backend);
            if (out_status) {
                *out_status = PRISM_ERR_UNSUPPORTED;
            }
            return nullptr;
        }
        PRISM_LOG_WARN("platform: native windowing unavailable; falling back to headless");
    } else {
        PRISM_LOG_ERROR("platform: unknown backend '%s'", backend);
        if (out_status) {
            *out_status = PRISM_ERR_NOT_FOUND;
        }
        return nullptr;
    }

    if (out_status) {
        *out_status = PRISM_OK;
    }
    return std::make_unique<HeadlessWindow>(config);
}

} // namespace prism::plat
