// engine/widgets/retained.cpp
#include "engine/widgets/retained.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "backends/software/rasterizer.h"
#include "engine/core/log.h"

namespace prism::rt {
namespace {

float effective(float value, float fallback) { return value >= 0.0f ? value : fallback; }

} // namespace

// ------------------------------------------------------------------ Label --

Label::Label(std::string text) : text_(std::move(text)) {}

Vec2 Label::measure(const ui::Painter& painter) const {
    return painter.measure_text(text_.c_str());
}

void Label::paint(ui::Painter& painter) {
    painter.text({rect_.x, rect_.y + (rect_.height - painter.font().line_height()) * 0.5f},
                 text_.c_str(), nullptr, painter.theme().text);
}

void Label::update(const InputState&) {}

// ----------------------------------------------------------------- Button --

Button::Button(std::string label) : label_(std::move(label)) {}

Vec2 Button::measure(const ui::Painter& painter) const {
    const char *b, *e;
    ui::Painter::split_label(label_.c_str(), &b, &e);
    const Vec2 ts = painter.font().measure(b, e);
    return {std::max(88.0f, ts.x + 34.0f), painter.theme().item_height};
}

void Button::paint(ui::Painter& painter) {
    painter.button(rect_, label_.c_str(), hovered_state_, pressed_);
}

void Button::update(const InputState& input) {
    const bool over = hovered(input);
    hovered_state_ = over;
    if (over && input.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
        pressed_ = true;
    }
    if (pressed_ && input.mouse_released(PRISM_MOUSE_BUTTON_LEFT)) {
        if (over && on_clicked_) {
            on_clicked_();
        }
        pressed_ = false;
    }
}

// -------------------------------------------------------------- Checkbox --

Checkbox::Checkbox(std::string label, bool value)
    : label_(std::move(label)), value_(value) {}

Vec2 Checkbox::measure(const ui::Painter& painter) const {
    const char *b, *e;
    ui::Painter::split_label(label_.c_str(), &b, &e);
    const Vec2 ts = painter.font().measure(b, e);
    return {ts.x + 18.0f + painter.theme().item_spacing_x, painter.theme().item_height};
}

void Checkbox::paint(ui::Painter& painter) {
    const float box_size = 18.0f;
    const char *b, *e;
    ui::Painter::split_label(label_.c_str(), &b, &e);
    const Vec2 ts = painter.font().measure(b, e);
    painter.text({rect_.x, rect_.y + (rect_.height - ts.y) * 0.5f}, b, e,
                 painter.theme().text);
    const Rect box{rect_.x + rect_.width - box_size, rect_.y + (rect_.height - box_size) * 0.5f,
                   box_size, box_size};
    painter.checkbox_box(box, value_, hovered_state_, pressed_state_);
}

void Checkbox::update(const InputState& input) {
    const bool over = hovered(input);
    hovered_state_ = over;
    pressed_state_ = over && input.mouse_down(PRISM_MOUSE_BUTTON_LEFT);
    if (over && input.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
        value_ = !value_;
        if (on_changed_) {
            on_changed_(value_);
        }
    }
}

// ----------------------------------------------------------- SliderFloat --

SliderFloat::SliderFloat(std::string label, float value, float v_min, float v_max)
    : label_(std::move(label)), v_min_(v_min), v_max_(v_max) {
    set_value(value);
}

void SliderFloat::set_value(float value) {
    value_ = clamp(value, v_min_, v_max_);
}

Vec2 SliderFloat::measure(const ui::Painter& painter) const {
    return {220.0f, painter.theme().item_height};
}

Rect SliderFloat::track_rect() const {
    const char *b, *e;
    ui::Painter::split_label(label_.c_str(), &b, &e);
    (void)b;
    (void)e;
    const float label_w = std::min(label_width_, rect_.width * 0.4f);
    const float track_x = rect_.x + label_w + 10.0f;
    return {track_x, rect_.y + (rect_.height - 18.0f) * 0.5f, rect_.x + rect_.width - track_x,
            18.0f};
}

void SliderFloat::paint(ui::Painter& painter) {
    const char *b, *e;
    ui::Painter::split_label(label_.c_str(), &b, &e);
    const Vec2 ts = painter.font().measure(b, e);
    label_width_ = std::min(ts.x + 4.0f, rect_.width * 0.4f);
    painter.text({rect_.x, rect_.y + (rect_.height - ts.y) * 0.5f}, b, e,
                 painter.theme().text);
    const float fraction = clamp((value_ - v_min_) / std::max(v_max_ - v_min_, 1e-6f), 0.0f, 1.0f);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.2f", value_);
    painter.slider_track(track_rect(), fraction, buf, hovered_state_, dragging_);
}

void SliderFloat::update(const InputState& input) {
    const Rect track = track_rect();
    const bool over = hovered(input);
    hovered_state_ = over;
    if (over && input.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
        dragging_ = true;
    }
    if (dragging_) {
        if (input.mouse_down(PRISM_MOUSE_BUTTON_LEFT)) {
            const float t = clamp((input.mouse_pos().x - track.x) /
                                      std::max(track.width, 1.0f),
                                  0.0f, 1.0f);
            const float nv = v_min_ + (v_max_ - v_min_) * t;
            if (nv != value_) {
                value_ = nv;
                if (on_changed_) {
                    on_changed_(value_);
                }
            }
        } else {
            dragging_ = false;
        }
    }
}

// ---------------------------------------------------------------- Layout --

Layout::Layout(Axis axis) : axis_(axis) {}

Widget* Layout::add(std::unique_ptr<Widget> child) {
    if (!child) {
        return nullptr;
    }
    Widget* raw = child.get();
    children_.push_back(std::move(child));
    return raw;
}

Vec2 Layout::measure(const ui::Painter& painter) const {
    const Theme& t = painter.theme();
    const float pad = effective(padding_, t.window_padding_x * 0.5f);
    const float gap = effective(spacing_, t.item_spacing_y);
    float main = 0.0f, cross = 0.0f;
    for (const auto& child : children_) {
        const Vec2 m = child->measure(painter);
        if (axis_ == Axis::Vertical) {
            main += m.y;
            cross = std::max(cross, m.x);
        } else {
            main += m.x;
            cross = std::max(cross, m.y);
        }
    }
    if (!children_.empty()) {
        main += gap * float(children_.size() - 1);
    }
    if (axis_ == Axis::Vertical) {
        return {cross + pad * 2.0f, main + pad * 2.0f};
    }
    return {main + pad * 2.0f, cross + pad * 2.0f};
}

void Layout::layout_into(const Rect& area, const ui::Painter& painter) {
    const Theme& t = painter.theme();
    const float pad = effective(padding_, t.window_padding_x * 0.5f);
    const float gap = effective(spacing_, t.item_spacing_y);
    set_rect(area);
    const Rect inner = area.expand(-pad);
    float cursor = axis_ == Axis::Vertical ? inner.y : inner.x;
    for (const auto& child : children_) {
        const Vec2 m = child->measure(painter);
        if (axis_ == Axis::Vertical) {
            const float w = child->stretches_cross_axis() ? inner.width : m.x;
            child->set_rect({inner.x, cursor, w, m.y});
            if (auto* layout = dynamic_cast<Layout*>(child.get())) {
                layout->layout_into(child->rect(), painter);
            }
            cursor += m.y + gap;
        } else {
            const float h = child->stretches_cross_axis() ? inner.height : m.y;
            child->set_rect({cursor, inner.y, m.x, h});
            if (auto* layout = dynamic_cast<Layout*>(child.get())) {
                layout->layout_into(child->rect(), painter);
            }
            cursor += m.x + gap;
        }
    }
}

void Layout::paint(ui::Painter& painter) {
    for (const auto& child : children_) {
        child->paint(painter);
    }
}

void Layout::update(const InputState& input) {
    for (const auto& child : children_) {
        child->update(input);
    }
}

// ---------------------------------------------------------------- Window --

Window::Window(std::string title, float width, float height)
    : title_(std::move(title)), size_{width, height}, theme_(theme_dark()),
      font_(std::make_unique<r::Font>()) {
    size_t ttf_size = 0;
    const void* ttf = r::default_font_ttf(&ttf_size);
    if (!font_->load_from_memory(ttf, ttf_size, theme_.font_size)) {
        PRISM_LOG_ERROR("retained window: font atlas build failed");
    }
}

void Window::set_layout(std::unique_ptr<Layout> root) {
    root_ = std::move(root);
}

void Window::handle_event(const prism_event& event) {
    input_.apply_event(event);
    if (root_) {
        root_->update(input_);
    }
    // Edge-triggered flags are consumed by the dispatch above.
    input_.begin_frame();
}

void Window::layout() {
    if (!root_) {
        return;
    }
    ui::Painter painter(draw_, *font_, theme_);
    const Rect body{1.0f, theme_.title_bar_height, size_.x - 2.0f,
                    size_.y - theme_.title_bar_height - 1.0f};
    root_->layout_into(body, painter);
}

void Window::paint() {
    draw_.reset(Rect{0.0f, 0.0f, size_.x, size_.y});
    ui::Painter painter(draw_, *font_, theme_);
    painter.panel_background(Rect{0.0f, 0.0f, size_.x, size_.y}, title_.c_str(), true);
    if (root_) {
        draw_.push_clip_rect(Rect{1.0f, theme_.title_bar_height, size_.x - 2.0f,
                                  size_.y - theme_.title_bar_height - 1.0f});
        root_->paint(painter);
        draw_.pop_clip_rect();
    }
}

void Window::render_software(uint8_t* rgba, int width, int height, int stride) {
    const float scale = size_.x > 0.0f ? float(width) / size_.x : 1.0f;
    if (scale > 0.0f && scale != font_raster_scale_) {
        // Re-rasterize the atlas at the target scale so text stays crisp.
        size_t ttf_size = 0;
        const void* ttf = r::default_font_ttf(&ttf_size);
        if (font_->load_from_memory(ttf, ttf_size, theme_.font_size, scale)) {
            font_raster_scale_ = scale;
        }
    }
    layout();
    paint();
    sw::RenderTarget target{rgba, width, height, stride};
    sw::render(draw_, font_->atlas_pixels(), font_->atlas_width(), font_->atlas_height(),
               target, theme_.window_bg, scale > 0.0f ? scale : 1.0f);
}

} // namespace prism::rt
