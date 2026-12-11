// prismgui.hpp — idiomatic C++ API for PRISMGUI.
//
// A header-only convenience layer over the stable C ABI (prismgui.h): the
// ABI is the interoperability foundation; this header gives C++ its
// language-appropriate face.  Both programming models are available and can
// even be mixed in one program:
//
// Immediate mode (Dear ImGui style) — prism::im / PRISM:: free functions:
//
//     prism::Context ui;
//     ui.BeginFrame(1280, 800);
//     if (PRISM::Begin("Application")) {
//         PRISM::Text("Hello World");
//         if (PRISM::Button("Click Me")) { /* Action */ }
//     }
//     PRISM::End();
//     ui.EndFrame();
//
// Retained mode (Qt / PySide style) — PRISM:: factories + objects:
//
//     auto window  = PRISM::Window("Application", 640, 480);
//     auto layout  = PRISM::VerticalLayout();
//     layout->Add(PRISM::Label("Hello World"));
//     layout->Add(PRISM::Button("Click Me"));
//     window->SetLayout(layout);
//     window->Show();
//
// Note on PRISM::Button: in `if (PRISM::Button(...))` the result converts to
// bool (immediate click test against the current frame); passed to
// Layout::Add() it converts to a retained widget.  Both specification
// examples therefore work verbatim; the unambiguous spellings
// prism::im::Button(...) and prism::Button are available too.
//
// SPDX-License-Identifier: MIT
#ifndef PRISMGUI_PRISMGUI_HPP
#define PRISMGUI_PRISMGUI_HPP

#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "prismgui.h"

namespace prism {

// --------------------------------------------------------------------------
// Error handling
// --------------------------------------------------------------------------

class Error : public std::runtime_error {
public:
    explicit Error(prism_status status)
        : std::runtime_error(prism_status_string(status)), status_(status) {}
    prism_status status() const { return status_; }

private:
    prism_status status_;
};

inline void check(prism_status status) {
    if (status != PRISM_OK) {
        throw Error(status);
    }
}

// --------------------------------------------------------------------------
// Context (shared by both programming models)
// --------------------------------------------------------------------------

class Context;

namespace detail {

inline Context*& current_context() {
    static thread_local Context* ctx = nullptr;
    return ctx;
}

} // namespace detail

class Context {
public:
    struct Config {
        std::string font_path;  // empty: built-in font
        float font_size = 0.0f; // 0: theme default
        std::string theme = "dark";
        float dpi_scale = 0.0f; // 0: 1.0
    };

    Context() : Context(Config()) {}
    explicit Context(const Config& config) {
        prism_config c{};
        c.struct_size = sizeof(c);
        c.font_path = config.font_path.empty() ? nullptr : config.font_path.c_str();
        c.font_size = config.font_size;
        c.theme_name = config.theme.c_str();
        c.dpi_scale = config.dpi_scale;
        check(prism_create(&c, &ctx_));
        if (detail::current_context() == nullptr) {
            MakeCurrent();
        }
    }
    ~Context() {
        if (ctx_) {
            if (detail::current_context() == this) {
                detail::current_context() = nullptr;
            }
            prism_destroy(ctx_);
        }
    }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    void MakeCurrent() { detail::current_context() = this; }

    void BeginFrame(float width, float height, float dpi_scale = 1.0f,
                    double time_seconds = 0.0) {
        prism_frame_params p{};
        p.struct_size = sizeof(p);
        p.display_width = width;
        p.display_height = height;
        p.dpi_scale = dpi_scale;
        p.time_seconds = time_seconds;
        prism_begin_frame(ctx_, &p);
    }
    void EndFrame() { prism_end_frame(ctx_); }
    void PushEvent(const prism_event& event) { prism_push_event(ctx_, &event); }
    void SetTheme(const char* name) { check(prism_set_theme(ctx_, name)); }

    prism_draw_data DrawData() const {
        prism_draw_data data{};
        prism_get_draw_data(ctx_, &data);
        return data;
    }
    std::vector<uint8_t> Render(int width, int height) const {
        std::vector<uint8_t> rgba(size_t(width) * size_t(height) * 4);
        check(prism_render_software(ctx_, rgba.data(), uint32_t(width), uint32_t(height),
                                    uint32_t(width) * 4));
        return rgba;
    }
    void WritePNG(const char* path, int width, int height) const {
        const std::vector<uint8_t> rgba = Render(width, height);
        check(prism_write_png(path, rgba.data(), uint32_t(width), uint32_t(height),
                              uint32_t(width) * 4));
    }

    prism_context* handle() const { return ctx_; }

private:
    prism_context* ctx_ = nullptr;
};

// --------------------------------------------------------------------------
// Immediate mode
// --------------------------------------------------------------------------

namespace im {

inline Context& Current() {
    Context* ctx = detail::current_context();
    if (!ctx) {
        throw Error(PRISM_ERR_STATE);
    }
    return *ctx;
}

inline void SetNextWindowPos(float x, float y) {
    prism_set_next_window_pos(Current().handle(), x, y);
}
inline void SetNextWindowSize(float w, float h) {
    prism_set_next_window_size(Current().handle(), w, h);
}
inline bool Begin(const char* title) {
    return prism_begin_panel(Current().handle(), title) != 0;
}
inline void End() { prism_end_panel(Current().handle()); }
inline void Text(const char* text) { prism_text(Current().handle(), text); }
inline void TextColored(prism_color color, const char* text) {
    prism_text_colored(Current().handle(), color, text);
}
inline bool Button(const char* label) { return prism_button(Current().handle(), label) != 0; }
inline bool Checkbox(const char* label, bool* value) {
    int32_t v = value && *value ? 1 : 0;
    const bool changed = prism_checkbox(Current().handle(), label, &v) != 0;
    if (value) {
        *value = v != 0;
    }
    return changed;
}
inline bool SliderFloat(const char* label, float* value, float v_min, float v_max,
                        const char* fmt = "%.2f") {
    return prism_slider_float(Current().handle(), label, value, v_min, v_max, fmt) != 0;
}
inline bool InputText(const char* label, char* buf, size_t buf_size) {
    return prism_input_text(Current().handle(), label, buf, buf_size) != 0;
}
inline void ProgressBar(float fraction, float width = 0.0f, const char* overlay = nullptr) {
    prism_progress_bar(Current().handle(), fraction, width, overlay);
}
inline void Separator() { prism_separator(Current().handle()); }
inline void SameLine(float spacing = -1.0f) { prism_same_line(Current().handle(), spacing); }
inline void Spacing() { prism_spacing(Current().handle()); }

} // namespace im

// --------------------------------------------------------------------------
// Retained mode
// --------------------------------------------------------------------------

class Widget {
public:
    virtual ~Widget() {
        if (handle_ && owns_handle_) {
            prism_widget_destroy(handle_);
        }
    }
    Widget(const Widget&) = delete;
    Widget& operator=(const Widget&) = delete;

    prism_rect Rect() const { return prism_widget_get_rect(handle_); }
    prism_widget* handle() const { return handle_; }

protected:
    explicit Widget(prism_widget* handle) : handle_(handle) {
        if (!handle) {
            throw Error(PRISM_ERR_OUT_OF_MEMORY);
        }
    }
    friend class Layout;
    prism_widget* handle_ = nullptr;
    // Once added to a layout, the window owns the underlying handle.
    bool owns_handle_ = true;
};

class Label : public Widget {
public:
    explicit Label(const char* text) : Widget(prism_label_create(text)) {}
};

class Button : public Widget {
public:
    explicit Button(const char* label) : Widget(prism_button_create(label)) {
        prism_widget_set_callback(handle_, &Button::trampoline, this);
    }
    void OnClicked(std::function<void()> callback) { callback_ = std::move(callback); }

private:
    static void trampoline(prism_widget*, void* user) {
        auto* self = static_cast<Button*>(user);
        if (self->callback_) {
            self->callback_();
        }
    }
    std::function<void()> callback_;
};

class Checkbox : public Widget {
public:
    explicit Checkbox(const char* label, bool value = false)
        : Widget(prism_checkbox_create(label, value ? 1 : 0)) {
        prism_widget_set_callback(handle_, &Checkbox::trampoline, this);
    }
    bool Value() const { return prism_checkbox_get_value(handle_) != 0; }
    void SetValue(bool value) { prism_checkbox_set_value(handle_, value ? 1 : 0); }
    void OnChanged(std::function<void(bool)> callback) { callback_ = std::move(callback); }

private:
    static void trampoline(prism_widget* widget, void* user) {
        auto* self = static_cast<Checkbox*>(user);
        if (self->callback_) {
            self->callback_(prism_checkbox_get_value(widget) != 0);
        }
    }
    std::function<void(bool)> callback_;
};

class SliderFloat : public Widget {
public:
    SliderFloat(const char* label, float value, float v_min, float v_max)
        : Widget(prism_slider_float_create(label, value, v_min, v_max)) {
        prism_widget_set_callback(handle_, &SliderFloat::trampoline, this);
    }
    float Value() const { return prism_slider_get_value(handle_); }
    void SetValue(float value) { prism_slider_set_value(handle_, value); }
    void OnChanged(std::function<void(float)> callback) { callback_ = std::move(callback); }

private:
    static void trampoline(prism_widget* widget, void* user) {
        auto* self = static_cast<SliderFloat*>(user);
        if (self->callback_) {
            self->callback_(prism_slider_get_value(widget));
        }
    }
    std::function<void(float)> callback_;
};

class Layout {
public:
    virtual ~Layout() {
        if (handle_ && owns_handle_) {
            prism_layout_destroy(handle_);
        }
    }
    Layout(const Layout&) = delete;
    Layout& operator=(const Layout&) = delete;

    void Add(std::shared_ptr<Widget> child) {
        check(prism_layout_add(handle_, child->handle()));
        child->owns_handle_ = false; // owned by the window once attached
        children_.push_back(std::move(child));
    }
    void SetPadding(float padding) { prism_layout_set_padding(handle_, padding); }
    void SetSpacing(float spacing) { prism_layout_set_spacing(handle_, spacing); }
    prism_layout* handle() const { return handle_; }

protected:
    explicit Layout(prism_layout* handle) : handle_(handle) {
        if (!handle) {
            throw Error(PRISM_ERR_OUT_OF_MEMORY);
        }
    }
    friend class Window;
    prism_layout* handle_ = nullptr;
    bool owns_handle_ = true;
    std::vector<std::shared_ptr<Widget>> children_;
};

class VerticalLayout : public Layout {
public:
    VerticalLayout() : Layout(prism_vlayout_create()) {}
};

class HorizontalLayout : public Layout {
public:
    HorizontalLayout() : Layout(prism_hlayout_create()) {}
};

class Window {
public:
    Window(const char* title, float width = 640.0f, float height = 480.0f)
        : window_(prism_window_create(title, width, height)) {
        if (!window_) {
            throw Error(PRISM_ERR_OUT_OF_MEMORY);
        }
    }
    ~Window() {
        if (window_) {
            prism_window_destroy(window_);
        }
    }
    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;

    void SetLayout(std::shared_ptr<Layout> layout) {
        check(prism_window_set_layout(window_, layout->handle()));
        layout->owns_handle_ = false;
        layout_ = std::move(layout);
    }
    void HandleEvent(const prism_event& event) { prism_window_handle_event(window_, &event); }
    void Relayout() { check(prism_window_layout(window_)); }
    void Paint() { check(prism_window_paint(window_)); }

    std::vector<uint8_t> Render(int width, int height) {
        std::vector<uint8_t> rgba(size_t(width) * size_t(height) * 4);
        check(prism_window_render_software(window_, rgba.data(), uint32_t(width),
                                           uint32_t(height), uint32_t(width) * 4));
        return rgba;
    }

    // Runs a native window event loop until closed (Win32 / X11); returns
    // immediately when no display is available.
    void Show() {
        prism_window_config config{};
        config.struct_size = sizeof(config);
        config.title = "PRISMGUI";
        config.width = 1280;
        config.height = 800;
        config.resizable = 1;
        config.high_dpi = 1;
        prism_platform_window* native = nullptr;
        check(prism_platform_window_create(&config, &native));
        if (std::strcmp(prism_platform_window_backend(native), "headless") == 0) {
            prism_platform_window_destroy(native);
            return;
        }
        float width = 0.0f, height = 0.0f;
        std::vector<uint8_t> rgba;
        while (!prism_platform_window_should_close(native)) {
            prism_platform_window_get_size(native, &width, &height);
            const int w = int(width) > 0 ? int(width) : 1;
            const int h = int(height) > 0 ? int(height) : 1;
            if (rgba.size() != size_t(w) * h * 4) {
                rgba.assign(size_t(w) * h * 4, 0);
            }
            prism_event events[64];
            const uint32_t count = prism_platform_window_poll_events(native, events, 64);
            for (uint32_t i = 0; i < count; ++i) {
                if (events[i].type == PRISM_EVENT_WINDOW_CLOSE) {
                    prism_platform_window_request_close(native);
                }
                HandleEvent(events[i]);
            }
            check(prism_window_render_software(window_, rgba.data(), uint32_t(w),
                                               uint32_t(h), uint32_t(w) * 4));
            check(prism_platform_window_present(native, rgba.data(), uint32_t(w),
                                                uint32_t(h), uint32_t(w) * 4));
        }
        prism_platform_window_destroy(native);
    }

    prism_window* handle() const { return window_; }

private:
    prism_window* window_ = nullptr;
    std::shared_ptr<Layout> layout_;
};

} // namespace prism

// --------------------------------------------------------------------------
// The specification's PRISM:: namespace: immediate free functions plus
// retained factories with the exact spellings from the master spec.
// --------------------------------------------------------------------------

namespace PRISM {

// --- retained factories ----------------------------------------------------
inline std::shared_ptr<prism::Window> Window(const char* title, float width = 640.0f,
                                             float height = 480.0f) {
    return std::make_shared<prism::Window>(title, width, height);
}
inline std::shared_ptr<prism::VerticalLayout> VerticalLayout() {
    return std::make_shared<prism::VerticalLayout>();
}
inline std::shared_ptr<prism::HorizontalLayout> HorizontalLayout() {
    return std::make_shared<prism::HorizontalLayout>();
}
inline std::shared_ptr<prism::Label> Label(const char* text) {
    return std::make_shared<prism::Label>(text);
}

// PRISM::Button serves both specification examples: converts to bool for
// immediate-mode click tests and to a retained widget for Layout::Add().
class ButtonResult {
public:
    explicit ButtonResult(const char* label) : label_(label) {}

    // `if (PRISM::Button("Click Me"))` — immediate-mode click test.
    explicit operator bool() const { return prism::im::Button(label_.c_str()); }
    // `layout->Add(PRISM::Button("Click Me"))` — retained widget.
    operator std::shared_ptr<prism::Widget>() const {
        return std::make_shared<prism::Button>(label_.c_str());
    }

private:
    std::string label_;
};
inline ButtonResult Button(const char* label) { return ButtonResult(label); }

inline std::shared_ptr<prism::Checkbox> Checkbox(const char* label, bool value = false) {
    return std::make_shared<prism::Checkbox>(label, value);
}
inline std::shared_ptr<prism::SliderFloat> SliderFloat(const char* label, float value,
                                                       float v_min, float v_max) {
    return std::make_shared<prism::SliderFloat>(label, value, v_min, v_max);
}

// --- immediate free functions ---------------------------------------------
inline bool Begin(const char* title) { return prism::im::Begin(title); }
inline void End() { prism::im::End(); }
inline void Text(const char* text) { prism::im::Text(text); }
inline void TextColored(prism_color color, const char* text) {
    prism::im::TextColored(color, text);
}
inline void SetNextWindowPos(float x, float y) { prism::im::SetNextWindowPos(x, y); }
inline void SetNextWindowSize(float w, float h) { prism::im::SetNextWindowSize(w, h); }
inline bool InputText(const char* label, char* buf, size_t buf_size) {
    return prism::im::InputText(label, buf, buf_size);
}
inline void ProgressBar(float fraction, float width = 0.0f, const char* overlay = nullptr) {
    prism::im::ProgressBar(fraction, width, overlay);
}
inline void Separator() { prism::im::Separator(); }
inline void SameLine(float spacing = -1.0f) { prism::im::SameLine(spacing); }
inline void Spacing() { prism::im::Spacing(); }

} // namespace PRISM

#endif // PRISMGUI_PRISMGUI_HPP
