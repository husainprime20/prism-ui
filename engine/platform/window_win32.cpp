// engine/platform/window_win32.cpp — Win32 window backend (Windows 10/11).
//
// Message pump translates Win32 input messages into prism_event PODs and
// presents RGBA8 frames through a DIB section (software path).  Compiled
// only on Windows.
#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <windowsx.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "engine/platform/platform.h"

namespace prism::plat {
namespace {

constexpr wchar_t kClassName[] = L"PRISMGUI_WindowClass";

prism_key map_vk(WPARAM vk) {
    switch (vk) {
    case VK_ESCAPE: return PRISM_KEY_ESCAPE;
    case VK_RETURN: return PRISM_KEY_ENTER;
    case VK_TAB: return PRISM_KEY_TAB;
    case VK_BACK: return PRISM_KEY_BACKSPACE;
    case VK_DELETE: return PRISM_KEY_DELETE;
    case VK_LEFT: return PRISM_KEY_LEFT;
    case VK_RIGHT: return PRISM_KEY_RIGHT;
    case VK_UP: return PRISM_KEY_UP;
    case VK_DOWN: return PRISM_KEY_DOWN;
    case VK_HOME: return PRISM_KEY_HOME;
    case VK_END: return PRISM_KEY_END;
    case VK_PRIOR: return PRISM_KEY_PAGE_UP;
    case VK_NEXT: return PRISM_KEY_PAGE_DOWN;
    case VK_SPACE: return PRISM_KEY_SPACE;
    default: return PRISM_KEY_NONE;
    }
}

class Win32Window final : public PlatformWindow {
public:
    ~Win32Window() override {
        if (hdc_ && hwnd_) {
            ReleaseDC(hwnd_, hdc_);
        }
        if (hwnd_) {
            DestroyWindow(hwnd_);
        }
        if (bitmap_) {
            DeleteObject(bitmap_);
        }
        if (memory_dc_) {
            DeleteDC(memory_dc_);
        }
        if (class_registered_) {
            UnregisterClassW(kClassName, GetModuleHandleW(nullptr));
        }
    }

    bool init(const prism_window_config& config) {
        // Per-monitor DPI awareness when requested (Windows 10 1703+).
        if (config.high_dpi) {
            using SetCtxFn = BOOL(WINAPI*)(DPI_AWARENESS_CONTEXT);
            if (HMODULE user32 = GetModuleHandleW(L"user32.dll")) {
                if (auto set_ctx = reinterpret_cast<SetCtxFn>(
                        GetProcAddress(user32, "SetProcessDpiAwarenessContext"))) {
                    set_ctx(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
                }
            }
        }

        HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = &Win32Window::wnd_proc;
        wc.hInstance = instance;
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        wc.hbrBackground = nullptr;
        wc.lpszClassName = kClassName;
        if (!RegisterClassW(&wc)) {
            return false;
        }
        class_registered_ = true;

        width_ = config.width > 0 ? int(config.width) : 1280;
        height_ = config.height > 0 ? int(config.height) : 800;
        const DWORD style = config.resizable
                                ? DWORD(WS_OVERLAPPEDWINDOW)
                                : DWORD(WS_OVERLAPPEDWINDOW & ~(WS_THICKFRAME | WS_MAXIMIZEBOX));

        RECT rect{0, 0, LONG(width_), LONG(height_)};
        AdjustWindowRect(&rect, style, FALSE);

        std::wstring title = L"PRISMGUI";
        if (config.title) {
            const int len = MultiByteToWideChar(CP_UTF8, 0, config.title, -1, nullptr, 0);
            if (len > 0) {
                std::vector<wchar_t> buf(static_cast<size_t>(len));
                MultiByteToWideChar(CP_UTF8, 0, config.title, -1, buf.data(), len);
                title.assign(buf.data());
            }
        }

        hwnd_ = CreateWindowExW(0, kClassName, title.c_str(), style, CW_USEDEFAULT,
                                CW_USEDEFAULT, rect.right - rect.left, rect.bottom - rect.top,
                                nullptr, nullptr, instance, this);
        if (!hwnd_) {
            return false;
        }
        hdc_ = GetDC(hwnd_);
        ShowWindow(hwnd_, SW_SHOW);
        return true;
    }

    bool should_close() const override { return should_close_; }
    void request_close() override {
        should_close_ = true;
        if (hwnd_) {
            PostMessageW(hwnd_, WM_CLOSE, 0, 0);
        }
    }

    uint32_t poll_events(prism_event* out, uint32_t max_events) override {
        MSG msg{};
        uint32_t count = 0;
        while (count < max_events && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                should_close_ = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
            while (count < max_events && !queue_.empty()) {
                out[count++] = queue_.front();
                queue_.pop_front();
            }
        }
        return count;
    }

    prism_status present(const uint8_t* rgba, uint32_t width, uint32_t height,
                         uint32_t stride) override {
        if (!rgba || width == 0 || height == 0 || !hdc_) {
            return PRISM_ERR_INVALID_ARGUMENT;
        }
        if (stride == 0) {
            stride = width * 4;
        }
        ensure_dib(int(width), int(height));

        // RGBA8 -> BGRA (DIB is 32bpp BGRX).
        for (uint32_t y = 0; y < height; ++y) {
            const uint8_t* src = rgba + size_t(y) * size_t(stride);
            uint8_t* dst = dib_pixels_ + size_t(y) * size_t(width) * 4;
            for (uint32_t x = 0; x < width; ++x) {
                dst[x * 4 + 0] = src[x * 4 + 2];
                dst[x * 4 + 1] = src[x * 4 + 1];
                dst[x * 4 + 2] = src[x * 4 + 0];
                dst[x * 4 + 3] = 255;
            }
        }
        BitBlt(hdc_, 0, 0, int(width), int(height), memory_dc_, 0, 0, SRCCOPY);
        return PRISM_OK;
    }

    void size(float& out_width, float& out_height) const override {
        out_width = float(width_);
        out_height = float(height_);
    }

    const char* backend_name() const override { return "win32"; }

    void* native_display() const override { return hwnd_; }
    void* native_window() const override { return hwnd_; }

private:
    void ensure_dib(int width, int height) {
        if (memory_dc_ && dib_width_ == width && dib_height_ == height) {
            return;
        }
        if (bitmap_) {
            DeleteObject(bitmap_);
            bitmap_ = nullptr;
        }
        if (!memory_dc_) {
            memory_dc_ = CreateCompatibleDC(hdc_);
        }
        BITMAPINFO bmi{};
        bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bmi.bmiHeader.biWidth = width;
        bmi.bmiHeader.biHeight = -height; // top-down
        bmi.bmiHeader.biPlanes = 1;
        bmi.bmiHeader.biBitCount = 32;
        bmi.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        bitmap_ = CreateDIBSection(memory_dc_, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bitmap_) {
            SelectObject(memory_dc_, bitmap_);
            dib_pixels_ = static_cast<uint8_t*>(bits);
            dib_width_ = width;
            dib_height_ = height;
        }
    }

    void push(const prism_event& event) { queue_.push_back(event); }

    static LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
        Win32Window* self = nullptr;
        if (msg == WM_NCCREATE) {
            auto* create = reinterpret_cast<CREATESTRUCTW*>(lparam);
            self = static_cast<Win32Window*>(create->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, LONG_PTR(self));
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
        self = reinterpret_cast<Win32Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!self) {
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }

        switch (msg) {
        case WM_CLOSE:
            self->should_close_ = true;
            {
                prism_event e{};
                e.type = PRISM_EVENT_WINDOW_CLOSE;
                self->push(e);
            }
            return 0;
        case WM_MOUSEMOVE: {
            prism_event e{};
            e.type = PRISM_EVENT_MOUSE_MOVE;
            e.data.mouse_move.x = float(GET_X_LPARAM(lparam));
            e.data.mouse_move.y = float(GET_Y_LPARAM(lparam));
            self->push(e);
            return 0;
        }
        case WM_LBUTTONDOWN:
        case WM_LBUTTONUP:
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_MBUTTONDOWN:
        case WM_MBUTTONUP: {
            prism_event e{};
            e.type = PRISM_EVENT_MOUSE_BUTTON;
            e.data.mouse_button.x = float(GET_X_LPARAM(lparam));
            e.data.mouse_button.y = float(GET_Y_LPARAM(lparam));
            e.data.mouse_button.pressed = (msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN ||
                                           msg == WM_MBUTTONDOWN)
                                              ? 1
                                              : 0;
            e.data.mouse_button.button =
                (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP) ? PRISM_MOUSE_BUTTON_LEFT
                : (msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP) ? PRISM_MOUSE_BUTTON_RIGHT
                                                                 : PRISM_MOUSE_BUTTON_MIDDLE;
            self->push(e);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            prism_event e{};
            e.type = PRISM_EVENT_MOUSE_SCROLL;
            e.data.mouse_scroll.dx = 0.0f;
            e.data.mouse_scroll.dy = float(GET_WHEEL_DELTA_WPARAM(wparam)) / float(WHEEL_DELTA);
            self->push(e);
            return 0;
        }
        case WM_KEYDOWN:
        case WM_KEYUP: {
            prism_event e{};
            e.type = PRISM_EVENT_KEY;
            e.data.key.key = int32_t(map_vk(wparam));
            e.data.key.pressed = (msg == WM_KEYDOWN) ? 1 : 0;
            e.flags = 0;
            if (GetKeyState(VK_SHIFT) & 0x8000) e.flags |= PRISM_MOD_SHIFT;
            if (GetKeyState(VK_CONTROL) & 0x8000) e.flags |= PRISM_MOD_CTRL;
            if (GetKeyState(VK_MENU) & 0x8000) e.flags |= PRISM_MOD_ALT;
            self->push(e);
            return 0;
        }
        case WM_CHAR: {
            if (wparam >= 0x20 || wparam == '\t') {
                prism_event e{};
                e.type = PRISM_EVENT_TEXT;
                // Encode the UTF-16 code unit as UTF-8 (BMP only; surrogate
                // pairs arrive as two WM_CHAR messages and are joined here).
                if (wparam >= 0xD800 && wparam < 0xDC00) {
                    self->surrogate_ = uint32_t(wparam);
                    return 0;
                }
                uint32_t cp = uint32_t(wparam);
                if (wparam >= 0xDC00 && wparam < 0xE000 && self->surrogate_ != 0) {
                    cp = 0x10000 + ((self->surrogate_ - 0xD800) << 10) + (uint32_t(wparam) - 0xDC00);
                    self->surrogate_ = 0;
                }
                char utf8[5] = {0};
                int len = 0;
                if (cp < 0x80) {
                    utf8[len++] = char(cp);
                } else if (cp < 0x800) {
                    utf8[len++] = char(0xC0 | (cp >> 6));
                    utf8[len++] = char(0x80 | (cp & 0x3F));
                } else if (cp < 0x10000) {
                    utf8[len++] = char(0xE0 | (cp >> 12));
                    utf8[len++] = char(0x80 | ((cp >> 6) & 0x3F));
                    utf8[len++] = char(0x80 | (cp & 0x3F));
                } else {
                    utf8[len++] = char(0xF0 | (cp >> 18));
                    utf8[len++] = char(0x80 | ((cp >> 12) & 0x3F));
                    utf8[len++] = char(0x80 | ((cp >> 6) & 0x3F));
                    utf8[len++] = char(0x80 | (cp & 0x3F));
                }
                std::memcpy(e.data.text.utf8, utf8, size_t(len) + 1);
                self->push(e);
            }
            return 0;
        }
        case WM_SIZE: {
            self->width_ = LOWORD(lparam);
            self->height_ = HIWORD(lparam);
            prism_event e{};
            e.type = PRISM_EVENT_WINDOW_RESIZE;
            e.data.resize.width = float(self->width_);
            e.data.resize.height = float(self->height_);
            self->push(e);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            BeginPaint(hwnd, &ps);
            EndPaint(hwnd, &ps);
            return 0;
        }
        default:
            return DefWindowProcW(hwnd, msg, wparam, lparam);
        }
    }

    HWND hwnd_ = nullptr;
    HDC hdc_ = nullptr;
    HDC memory_dc_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    uint8_t* dib_pixels_ = nullptr;
    int dib_width_ = 0;
    int dib_height_ = 0;
    int width_ = 0;
    int height_ = 0;
    bool should_close_ = false;
    bool class_registered_ = false;
    uint32_t surrogate_ = 0;
    std::deque<prism_event> queue_;
};

} // namespace

std::unique_ptr<PlatformWindow> create_win32_window(const prism_window_config& config) {
    auto window = std::make_unique<Win32Window>();
    if (!window->init(config)) {
        PRISM_LOG_ERROR("win32: window creation failed");
        return nullptr;
    }
    return window;
}

} // namespace prism::plat

#endif // _WIN32
