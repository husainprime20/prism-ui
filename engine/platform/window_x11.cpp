// engine/platform/window_x11.cpp — X11 window backend (Linux).
//
// The X11 client library is loaded at runtime (dlopen), so PRISMGUI builds
// and runs even on systems without X11 dev packages or libX11: the factory
// simply falls back to the headless backend.  Compile-time X11 types come
// from the vendored headers in third_party/x11 (kept in sync with upstream
// libX11 / xorgproto; see third_party/x11/README.md).
#if defined(__linux__)

#include <dlfcn.h>

#include <cstdlib>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

#define XUTIL_DEFINE_FUNCTIONS 1
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>

#include "engine/core/log.h"
#include "engine/platform/platform.h"

namespace prism::plat {
namespace {

struct X11Api {
    void* handle = nullptr;

    Display* (*XOpenDisplay)(const char*) = nullptr;
    int (*XCloseDisplay)(Display*) = nullptr;
    int (*XPending)(Display*) = nullptr;
    int (*XNextEvent)(Display*, XEvent*) = nullptr;
    int (*XFlush)(Display*) = nullptr;
    int (*XDefaultScreen)(Display*) = nullptr;
    Window (*XRootWindow)(Display*, int) = nullptr;
    Visual* (*XDefaultVisual)(Display*, int) = nullptr;
    int (*XDefaultDepth)(Display*, int) = nullptr;
    Window (*XCreateSimpleWindow)(Display*, Window, int, int, unsigned int, unsigned int,
                                  unsigned int, unsigned long, unsigned long) = nullptr;
    Window (*XCreateWindow)(Display*, Window, int, int, unsigned int, unsigned int,
                            unsigned int, int, unsigned int, Visual*, unsigned long,
                            XSetWindowAttributes*) = nullptr;
    Colormap (*XCreateColormap)(Display*, Window, Visual*, int) = nullptr;
    int (*XFreeColormap)(Display*, Colormap) = nullptr;
    int (*XFree)(void*) = nullptr;
    int (*XDestroyWindow)(Display*, Window) = nullptr;
    int (*XMapWindow)(Display*, Window) = nullptr;
    int (*XStoreName)(Display*, Window, const char*) = nullptr;
    int (*XSelectInput)(Display*, Window, long) = nullptr;
    int (*XResizeWindow)(Display*, Window, unsigned int, unsigned int) = nullptr;
    GC (*XCreateGC)(Display*, Drawable, unsigned long, XGCValues*) = nullptr;
    int (*XFreeGC)(Display*, GC) = nullptr;
    int (*XSetForeground)(Display*, GC, unsigned long) = nullptr;
    XImage* (*XCreateImage)(Display*, Visual*, unsigned int, int, int, char*, unsigned int,
                            unsigned int, int, int) = nullptr;
    int (*XDestroyImage)(XImage*) = nullptr;
    int (*XPutImage)(Display*, Drawable, GC, XImage*, int, int, int, int, unsigned int,
                     unsigned int) = nullptr;
    KeySym (*XLookupKeysym)(XKeyEvent*, int) = nullptr;
    int (*XLookupString)(XKeyEvent*, char*, int, KeySym*, XComposeStatus*) = nullptr;
    Atom (*XInternAtom)(Display*, const char*, int) = nullptr;
    int (*XSetWMProtocols)(Display*, Window, Atom*, int) = nullptr;

    bool load() {
        handle = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            handle = dlopen("libX11.so", RTLD_NOW | RTLD_LOCAL);
        }
        if (!handle) {
            return false;
        }
        bool ok = true;
        auto sym = [&](auto& fn, const char* name) {
            fn = reinterpret_cast<std::decay_t<decltype(fn)>>(dlsym(handle, name));
            if (!fn) {
                PRISM_LOG_WARN("x11: missing symbol %s", name);
                ok = false;
            }
        };
        sym(XOpenDisplay, "XOpenDisplay");
        sym(XCloseDisplay, "XCloseDisplay");
        sym(XPending, "XPending");
        sym(XNextEvent, "XNextEvent");
        sym(XFlush, "XFlush");
        sym(XDefaultScreen, "XDefaultScreen");
        sym(XRootWindow, "XRootWindow");
        sym(XDefaultVisual, "XDefaultVisual");
        sym(XDefaultDepth, "XDefaultDepth");
        sym(XCreateSimpleWindow, "XCreateSimpleWindow");
        sym(XCreateWindow, "XCreateWindow");
        sym(XCreateColormap, "XCreateColormap");
        sym(XFreeColormap, "XFreeColormap");
        sym(XFree, "XFree");
        sym(XDestroyWindow, "XDestroyWindow");
        sym(XMapWindow, "XMapWindow");
        sym(XStoreName, "XStoreName");
        sym(XSelectInput, "XSelectInput");
        sym(XResizeWindow, "XResizeWindow");
        sym(XCreateGC, "XCreateGC");
        sym(XFreeGC, "XFreeGC");
        sym(XSetForeground, "XSetForeground");
        sym(XCreateImage, "XCreateImage");
        sym(XDestroyImage, "XDestroyImage");
        sym(XPutImage, "XPutImage");
        sym(XLookupKeysym, "XLookupKeysym");
        sym(XLookupString, "XLookupString");
        sym(XInternAtom, "XInternAtom");
        sym(XSetWMProtocols, "XSetWMProtocols");
        return ok;
    }

    ~X11Api() {
        if (handle) {
            dlclose(handle);
        }
    }
};

prism_key map_keysym(KeySym sym) {
    switch (sym) {
    case XK_Escape: return PRISM_KEY_ESCAPE;
    case XK_Return:
    case XK_KP_Enter: return PRISM_KEY_ENTER;
    case XK_Tab: return PRISM_KEY_TAB;
    case XK_BackSpace: return PRISM_KEY_BACKSPACE;
    case XK_Delete: return PRISM_KEY_DELETE;
    case XK_Left: return PRISM_KEY_LEFT;
    case XK_Right: return PRISM_KEY_RIGHT;
    case XK_Up: return PRISM_KEY_UP;
    case XK_Down: return PRISM_KEY_DOWN;
    case XK_Home: return PRISM_KEY_HOME;
    case XK_End: return PRISM_KEY_END;
    case XK_Prior: return PRISM_KEY_PAGE_UP;
    case XK_Next: return PRISM_KEY_PAGE_DOWN;
    case XK_space: return PRISM_KEY_SPACE;
    default: return PRISM_KEY_NONE;
    }
}

class X11Window final : public PlatformWindow {
public:
    X11Window() : api_(std::make_unique<X11Api>()) {}
    ~X11Window() override {
        if (display_) {
            if (gc_) {
                api_->XFreeGC(display_, gc_);
            }
            if (window_) {
                api_->XDestroyWindow(display_, window_);
            }
            if (colormap_) {
                api_->XFreeColormap(display_, colormap_);
            }
            api_->XCloseDisplay(display_);
        }
    }

    bool init(const prism_window_config& config) {
        if (!api_->load()) {
            PRISM_LOG_WARN("x11: libX11 not available at runtime");
            return false;
        }
        display_ = api_->XOpenDisplay(nullptr);
        if (!display_) {
            PRISM_LOG_WARN("x11: cannot open display (is DISPLAY set?)");
            return false;
        }
        const int screen = api_->XDefaultScreen(display_);
        const Window root = api_->XRootWindow(display_, screen);
        visual_ = api_->XDefaultVisual(display_, screen);
        depth_ = api_->XDefaultDepth(display_, screen);

        // Prefer a GLX-capable visual when libGL is present so the window can
        // host OpenGL/Vulkan swapchains.  Falls back to the default visual.
        struct __GLXFBConfigRec;
        using GLXFBConfig = struct __GLXFBConfigRec*;
        if (void* libgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_LOCAL)) {
            using ChooseFn = GLXFBConfig* (*)(Display*, int, const int*, int*);
            using VisFn = XVisualInfo* (*)(Display*, GLXFBConfig);
            auto choose = reinterpret_cast<ChooseFn>(dlsym(libgl, "glXChooseFBConfig"));
            auto getvis = reinterpret_cast<VisFn>(dlsym(libgl, "glXGetVisualFromFBConfig"));
            if (choose && getvis) {
                const int attribs[] = {0x8001 /*GLX_X_VISUAL_TYPE*/,
                                       0x8002 /*GLX_TRUE_COLOR*/, 0x8010 /*GLX_DRAWABLE_TYPE*/,
                                       0x00000004 /*GLX_WINDOW_BIT*/, 0x8011 /*GLX_RENDER_TYPE*/,
                                       0x00000008 /*GLX_RGBA_BIT*/, 0};
                int n = 0;
                if (GLXFBConfig* configs = choose(display_, screen, attribs, &n)) {
                    if (n > 0) {
                        if (XVisualInfo* vi = getvis(display_, configs[0])) {
                            visual_ = vi->visual;
                            depth_ = vi->depth;
                            api_->XFree(vi);
                        }
                    }
                    api_->XFree(configs);
                }
            }
            dlclose(libgl);
        }

        width_ = config.width > 0 ? config.width : 1280;
        height_ = config.height > 0 ? config.height : 800;
        Visual* default_visual = api_->XDefaultVisual(display_, screen);
        if (api_->XCreateWindow && visual_ != default_visual) {
            // A window with a non-default visual MUST get a colormap created
            // for that visual, otherwise XCreateWindow fails with BadMatch on
            // most X servers (the classic GLX setup bug).
            XSetWindowAttributes swa{};
            swa.background_pixel = 0;
            unsigned long mask = 0x2; // CWBackPixel
            if (api_->XCreateColormap) {
                colormap_ = api_->XCreateColormap(display_, root, visual_,
                                                  0 /*AllocNone*/);
                swa.colormap = colormap_;
                mask |= 0x2000; // CWColormap
            }
            window_ =
                api_->XCreateWindow(display_, root, 64, 64, width_, height_, 0, depth_,
                                    1 /*InputOutput*/, visual_, mask, &swa);
        } else {
            window_ =
                api_->XCreateSimpleWindow(display_, root, 64, 64, width_, height_, 0, 0, 0);
        }
        if (!window_) {
            return false;
        }
        api_->XStoreName(display_, window_, config.title ? config.title : "PRISMGUI");
        api_->XSelectInput(display_, window_,
                           ExposureMask | KeyPressMask | KeyReleaseMask | ButtonPressMask |
                               ButtonReleaseMask | PointerMotionMask | StructureNotifyMask);

        wm_delete_window_ = api_->XInternAtom(display_, "WM_DELETE_WINDOW", 0);
        Atom protocols = wm_delete_window_;
        api_->XSetWMProtocols(display_, window_, &protocols, 1);

        gc_ = api_->XCreateGC(display_, window_, 0, nullptr);
        api_->XMapWindow(display_, window_);
        api_->XFlush(display_);
        return true;
    }

    bool should_close() const override { return should_close_; }
    void request_close() override { should_close_ = true; }

    uint32_t poll_events(prism_event* out, uint32_t max_events) override {
        uint32_t count = 0;
        while (count < max_events && (has_pending_text_ || api_->XPending(display_) > 0)) {
            if (has_pending_text_) {
                out[count++] = pending_text_;
                has_pending_text_ = false;
                continue;
            }
            XEvent ev{};
            api_->XNextEvent(display_, &ev);
            prism_event pe{};
            if (translate(ev, pe)) {
                out[count++] = pe;
            }
        }
        return count;
    }

    prism_status present(const uint8_t* rgba, uint32_t width, uint32_t height,
                         uint32_t stride) override {
        if (!rgba || width == 0 || height == 0) {
            return PRISM_ERR_INVALID_ARGUMENT;
        }
        if (stride == 0) {
            stride = width * 4;
        }
        if (width != width_ || height != height_) {
            width_ = width;
            height_ = height;
            api_->XResizeWindow(display_, window_, width, height);
        }
        // Convert RGBA8 -> native 0x00RRGGBB pixel values.
        std::vector<uint32_t> pixels(size_t(width) * size_t(height));
        for (uint32_t y = 0; y < height; ++y) {
            const uint8_t* row = rgba + size_t(y) * size_t(stride);
            uint32_t* dst = pixels.data() + size_t(y) * size_t(width);
            for (uint32_t x = 0; x < width; ++x) {
                const uint8_t* px = row + size_t(x) * 4;
                dst[x] = (uint32_t(px[0]) << 16) | (uint32_t(px[1]) << 8) | uint32_t(px[2]);
            }
        }
        XImage* image = api_->XCreateImage(display_, visual_, unsigned(depth_), ZPixmap, 0,
                                           reinterpret_cast<char*>(pixels.data()), width,
                                           height, 32, 0);
        if (!image) {
            return PRISM_ERR_PLATFORM;
        }
        api_->XPutImage(display_, window_, gc_, image, 0, 0, 0, 0, width, height);
        // XDestroyImage would free our buffer; detach before destroying.
        image->data = nullptr;
        api_->XDestroyImage(image);
        api_->XFlush(display_);
        return PRISM_OK;
    }

    void size(float& out_width, float& out_height) const override {
        out_width = float(width_);
        out_height = float(height_);
    }

    const char* backend_name() const override { return "x11"; }

    void* native_display() const override { return display_; }
    void* native_window() const override { return reinterpret_cast<void*>(window_); }

private:
    bool translate(const XEvent& ev, prism_event& out) {
        switch (ev.type) {
        case MotionNotify:
            out.type = PRISM_EVENT_MOUSE_MOVE;
            out.data.mouse_move.x = float(ev.xmotion.x);
            out.data.mouse_move.y = float(ev.xmotion.y);
            return true;
        case ButtonPress:
        case ButtonRelease: {
            const bool pressed = ev.type == ButtonPress;
            const unsigned button = ev.xbutton.button;
            if (button == 4 || button == 5) {
                if (!pressed) {
                    return false;
                }
                out.type = PRISM_EVENT_MOUSE_SCROLL;
                out.data.mouse_scroll.dx = 0.0f;
                out.data.mouse_scroll.dy = button == 4 ? -1.0f : 1.0f;
                return true;
            }
            int32_t mapped = -1;
            if (button == 1) mapped = PRISM_MOUSE_BUTTON_LEFT;
            if (button == 2) mapped = PRISM_MOUSE_BUTTON_MIDDLE;
            if (button == 3) mapped = PRISM_MOUSE_BUTTON_RIGHT;
            if (mapped < 0) {
                return false;
            }
            out.type = PRISM_EVENT_MOUSE_BUTTON;
            out.data.mouse_button.x = float(ev.xbutton.x);
            out.data.mouse_button.y = float(ev.xbutton.y);
            out.data.mouse_button.button = mapped;
            out.data.mouse_button.pressed = pressed ? 1 : 0;
            return true;
        }
        case KeyPress:
        case KeyRelease: {
            const bool pressed = ev.type == KeyPress;
            const KeySym sym = api_->XLookupKeysym(const_cast<XKeyEvent*>(&ev.xkey), 0);
            out.flags = 0;
            if (ev.xkey.state & ShiftMask) out.flags |= PRISM_MOD_SHIFT;
            if (ev.xkey.state & ControlMask) out.flags |= PRISM_MOD_CTRL;
            if (ev.xkey.state & Mod1Mask) out.flags |= PRISM_MOD_ALT;
            out.type = PRISM_EVENT_KEY;
            out.data.key.key = int32_t(map_keysym(sym));
            out.data.key.pressed = pressed ? 1 : 0;
            if (pressed) {
                // Emit a companion TEXT event for printable input.
                char buffer[PRISM_EVENT_TEXT_MAX + 1] = {0};
                KeySym lookup_sym = 0;
                const int len =
                    api_->XLookupString(const_cast<XKeyEvent*>(&ev.xkey), buffer,
                                        PRISM_EVENT_TEXT_MAX, &lookup_sym, nullptr);
                if (len > 0 && (unsigned char)buffer[0] >= 0x20) {
                    prism_event text_event{};
                    text_event.type = PRISM_EVENT_TEXT;
                    std::memcpy(text_event.data.text.utf8, buffer,
                                size_t(len) < PRISM_EVENT_TEXT_MAX ? size_t(len)
                                                                   : PRISM_EVENT_TEXT_MAX);
                    pending_text_ = text_event;
                    has_pending_text_ = true;
                }
            }
            return true;
        }
        case ConfigureNotify:
            if (ev.xconfigure.width != int(width_) || ev.xconfigure.height != int(height_)) {
                width_ = uint32_t(ev.xconfigure.width);
                height_ = uint32_t(ev.xconfigure.height);
                out.type = PRISM_EVENT_WINDOW_RESIZE;
                out.data.resize.width = float(width_);
                out.data.resize.height = float(height_);
                return true;
            }
            return false;
        case ClientMessage:
            if (Atom(ev.xclient.data.l[0]) == wm_delete_window_) {
                should_close_ = true;
                out.type = PRISM_EVENT_WINDOW_CLOSE;
                return true;
            }
            return false;
        default:
            return false;
        }
    }

    std::unique_ptr<X11Api> api_;
    Display* display_ = nullptr;
    ::Window window_ = 0;
    GC gc_ = nullptr;
    Visual* visual_ = nullptr;
    int depth_ = 24;
    Colormap colormap_ = 0;
    Atom wm_delete_window_ = 0;
    uint32_t width_ = 0;
    uint32_t height_ = 0;
    bool should_close_ = false;
    bool has_pending_text_ = false;
    prism_event pending_text_{};
};

} // namespace

std::unique_ptr<PlatformWindow> create_x11_window(const prism_window_config& config) {
    auto window = std::make_unique<X11Window>();
    if (!window->init(config)) {
        return nullptr;
    }
    return window;
}

} // namespace prism::plat

#endif // __linux__
