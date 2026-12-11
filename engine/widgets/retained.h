// engine/widgets/retained.h — retained-mode widget tree (Qt / PySide model).
//
// Widgets are objects with persistent state arranged in layouts.  They are
// painted by the same ui::Painter used by the immediate-mode API and driven
// by the same prism_event / InputState infrastructure.
#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "engine/core/types.h"
#include "engine/events/input.h"
#include "engine/rendering/draw_list.h"
#include "engine/rendering/font.h"
#include "engine/styling/theme.h"
#include "engine/widgets/painter.h"

namespace prism::rt {

class Widget {
public:
    virtual ~Widget() = default;

    virtual Vec2 measure(const ui::Painter& painter) const = 0;
    virtual void paint(ui::Painter& painter) = 0;
    // Called after every input event; dispatch using current input state.
    virtual void update(const InputState& input) = 0;
    // Whether the widget stretches along its layout's cross axis.
    virtual bool stretches_cross_axis() const { return true; }

    void set_rect(const Rect& rect) { rect_ = rect; }
    const Rect& rect() const { return rect_; }

protected:
    bool hovered(const InputState& input) const {
        return rect_.contains(input.mouse_pos());
    }
    Rect rect_{};
};

// ---------------------------------------------------------------- widgets --

class Label : public Widget {
public:
    explicit Label(std::string text);
    Vec2 measure(const ui::Painter& painter) const override;
    void paint(ui::Painter& painter) override;
    void update(const InputState& input) override;
    void set_text(std::string text) { text_ = std::move(text); }
    const std::string& text() const { return text_; }

private:
    std::string text_;
};

class Button : public Widget {
public:
    explicit Button(std::string label);
    Vec2 measure(const ui::Painter& painter) const override;
    void paint(ui::Painter& painter) override;
    void update(const InputState& input) override;
    bool stretches_cross_axis() const override { return false; }

    void set_on_clicked(std::function<void()> cb) { on_clicked_ = std::move(cb); }
    const std::string& label() const { return label_; }

private:
    std::string label_;
    std::function<void()> on_clicked_;
    bool pressed_ = false;
    bool hovered_state_ = false;
};

class Checkbox : public Widget {
public:
    explicit Checkbox(std::string label, bool value = false);
    Vec2 measure(const ui::Painter& painter) const override;
    void paint(ui::Painter& painter) override;
    void update(const InputState& input) override;

    bool value() const { return value_; }
    void set_value(bool value) { value_ = value; }
    void set_on_changed(std::function<void(bool)> cb) { on_changed_ = std::move(cb); }

private:
    std::string label_;
    bool value_ = false;
    bool hovered_state_ = false;
    bool pressed_state_ = false;
    std::function<void(bool)> on_changed_;
};

class SliderFloat : public Widget {
public:
    SliderFloat(std::string label, float value, float v_min, float v_max);
    Vec2 measure(const ui::Painter& painter) const override;
    void paint(ui::Painter& painter) override;
    void update(const InputState& input) override;

    float value() const { return value_; }
    void set_value(float value);
    void set_on_changed(std::function<void(float)> cb) { on_changed_ = std::move(cb); }

private:
    Rect track_rect() const;
    std::string label_;
    float value_ = 0.0f;
    float v_min_ = 0.0f;
    float v_max_ = 1.0f;
    bool dragging_ = false;
    bool hovered_state_ = false;
    mutable float label_width_ = 0.0f;
    std::function<void(float)> on_changed_;
};

// ---------------------------------------------------------------- layouts --

class Layout : public Widget {
public:
    enum class Axis { Vertical, Horizontal };

    explicit Layout(Axis axis);
    Vec2 measure(const ui::Painter& painter) const override;
    void paint(ui::Painter& painter) override;
    void update(const InputState& input) override;

    // Adds a child widget (layout takes ownership); returns the raw pointer
    // for convenience (configuration, tests).
    Widget* add(std::unique_ptr<Widget> child);
    void set_padding(float padding) { padding_ = padding; }
    void set_spacing(float spacing) { spacing_ = spacing; }
    size_t child_count() const { return children_.size(); }
    Widget* child(size_t index) const { return children_[index].get(); }

    // Assigns rects to all descendants within `area` (recursively).
    void layout_into(const Rect& area, const ui::Painter& painter);

private:
    Axis axis_;
    float padding_ = -1.0f;  // < 0: theme default
    float spacing_ = -1.0f;
    std::vector<std::unique_ptr<Widget>> children_;
};

// ----------------------------------------------------------------- window --

// A retained top-level window: chrome + root layout + its own frame output.
class Window {
public:
    Window(std::string title, float width, float height);

    void set_layout(std::unique_ptr<Layout> root);
    Layout* root() { return root_.get(); }

    // Event -> InputState -> widget tree dispatch.
    void handle_event(const prism_event& event);
    // Recomputes layout inside the content area.
    void layout();
    // Paints chrome + widgets into draw_list().
    void paint();

    // Convenience: handle_event + layout + paint in one call for simple apps
    // that treat each event as a frame tick.
    void step(const prism_event& event) {
        handle_event(event);
        layout();
        paint();
    }

    const r::DrawList& draw_list() const { return draw_; }
    const Theme& theme() const { return theme_; }
    const InputState& input() const { return input_; }
    void set_theme(const char* theme_name) { theme_ = theme_by_name(theme_name); }

    Vec2 size() const { return size_; }
    void set_size(Vec2 size) { size_ = size; }

    // Layout + paint + CPU render in one call.  The target may be larger
    // than size() (integer scale factors): text is re-rasterized crisply at
    // the target scale.
    void render_software(uint8_t* rgba, int width, int height, int stride);

private:
    std::string title_;
    Vec2 size_;
    std::unique_ptr<Layout> root_;
    InputState input_;
    Theme theme_;
    std::unique_ptr<r::Font> font_;
    float font_raster_scale_ = 1.0f;
    r::DrawList draw_;
};

} // namespace prism::rt
