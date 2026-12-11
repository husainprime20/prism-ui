// engine/widgets/immediate.cpp
#include "engine/widgets/immediate.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "backends/software/rasterizer.h"
#include "engine/core/log.h"

namespace prism::im {
namespace {

// Strip "##suffix" for display; the full string feeds the id hash.
void split_id(const char* label, const char** begin, const char** end,
              std::string& storage) {
    const char* b = label ? label : "";
    const char* e = b;
    while (*e && !(e[0] == '#' && e[1] == '#')) {
        ++e;
    }
    storage.assign(b, e);
    b = storage.c_str();
    e = b + storage.size();
    *begin = b;
    *end = e;
}

size_t utf8_prev(const char* text, size_t caret) {
    if (caret == 0) {
        return 0;
    }
    size_t i = caret - 1;
    while (i > 0 && (uint8_t(text[i]) & 0xC0) == 0x80) {
        --i;
    }
    return i;
}

size_t utf8_next_boundary(const char* text, size_t len, size_t caret) {
    if (caret >= len) {
        return len;
    }
    size_t i = caret + 1;
    while (i < len && (uint8_t(text[i]) & 0xC0) == 0x80) {
        ++i;
    }
    return i;
}

} // namespace

Context::Context() : theme_(theme_dark()) {}

Context::~Context() = default;

bool Context::initialize(const char* font_path, float font_size, const char* theme_name,
                         float raster_scale) {
    theme_ = theme_by_name(theme_name);
    raster_scale_ = raster_scale > 0.0f ? raster_scale : 1.0f;
    font_ = std::make_unique<r::Font>();
    float size = font_size > 0.0f ? font_size : theme_.font_size;
    bool ok = false;
    if (font_path && *font_path) {
        ok = font_->load_from_file(font_path, size, raster_scale_);
        if (!ok) {
            PRISM_LOG_WARN("font '%s' failed to load; using built-in font", font_path);
        }
    }
    if (!ok) {
        size_t ttf_size = 0;
        const void* ttf = r::default_font_ttf(&ttf_size);
        ok = font_->load_from_memory(ttf, ttf_size, size, raster_scale_);
    }
    if (!ok) {
        PRISM_LOG_ERROR("failed to build any font atlas");
    }
    return ok;
}

void Context::set_theme(const char* theme_name) {
    theme_ = theme_by_name(theme_name);
}

void Context::begin_frame(const FrameParams& params) {
    frame_ = params;
    in_frame_ = true;
    // Frame delta for animations: derived from the clock when provided.
    if (params.time_seconds > 0.0) {
        dt_ = last_time_ >= 0.0
                  ? float(std::min(std::max(params.time_seconds - last_time_, 0.0), 0.1))
                  : 1.0f / 60.0f;
        if (dt_ <= 0.0f) {
            dt_ = 1.0f / 1000.0f;
        }
        last_time_ = params.time_seconds;
    } else {
        dt_ = 1.0f / 60.0f;
    }
    input_.begin_frame();
    draw_.reset(Rect{0.0f, 0.0f, params.display_width, params.display_height});

    // Persistent root panel covering the display (for widgets outside a
    // titled panel).
    panel_stack_.clear();
    PanelFrame root;
    root.id = 0;
    root.is_root = true;
    root.rect = draw_.clip_rect();
    root.body = root.rect;
    root.cursor = {0.0f, 0.0f};
    root.content_min = root.cursor;
    root.content_max = root.cursor;
    panel_stack_.push_back(root);

    // NOTE: active_id_ intentionally persists across frames so that a press
    // in one frame and a release in a later frame still form one interaction.
    // If the button is already up (release consumed elsewhere), drop capture.
    if (!input_.mouse_down(PRISM_MOUSE_BUTTON_LEFT)) {
        active_id_ = 0;
    }
    last_item_rect_ = {};
    last_item_hovered_ = false;
    last_item_active_ = false;
    has_next_pos_ = false;
    has_next_size_ = false;
}

void Context::end_frame() {
    while (panel_stack_.size() > 1) {
        PRISM_LOG_WARN("end_frame: panel '%u' not ended; auto-ending", panel_stack_.back().id);
        end_panel();
    }
    panel_stack_.clear();
    in_frame_ = false;
}

void Context::push_event(const prism_event& event) {
    input_.apply_event(event);
}

// ------------------------------------------------------------- layout ----

float Context::content_width() const {
    const PanelFrame& p = panel_stack_.back();
    return std::max(0.0f, p.body.width - theme_.window_padding_x * 2.0f);
}

Rect Context::row_rect(float height) const {
    const PanelFrame& p = panel_stack_.back();
    return {p.body.x + theme_.window_padding_x, p.cursor.y, content_width(), height};
}

void Context::advance_after_item(const Rect& rect) {
    PanelFrame& p = panel_stack_.back();
    p.last_item = rect;
    last_item_rect_ = rect;
    p.content_max.x = std::max(p.content_max.x, rect.x + rect.width);
    p.content_max.y = std::max(p.content_max.y, rect.y + rect.height);
    p.cursor.x = p.body.x + theme_.window_padding_x;
    p.cursor.y = rect.y + rect.height + theme_.item_spacing_y;
}

uint32_t Context::item_id(const char* label) const {
    uint32_t seed = panel_stack_.back().id * 2654435761u + 1u;
    return hash_string(label ? label : "", seed);
}

bool Context::panel_obscured(uint32_t id, Vec2 mouse) const {
    // Topmost panel under the mouse wins; z_order_.back() is topmost.
    for (auto it = z_order_.rbegin(); it != z_order_.rend(); ++it) {
        auto found = panels_.find(*it);
        if (found == panels_.end()) {
            continue;
        }
        // Reconstruct the persistent panel rect (last known pos/size).
        const PanelPersist& ps = found->second;
        Rect r = Rect{ps.pos.x, ps.pos.y,
                      ps.size.x > 0 ? ps.size.x : ps.auto_size.x,
                      ps.size.y > 0 ? ps.size.y : ps.auto_size.y};
        if (r.contains(mouse)) {
            return *it != id;
        }
    }
    return false;
}

void Context::bump_z_order(uint32_t id) {
    auto it = std::find(z_order_.begin(), z_order_.end(), id);
    if (it != z_order_.end()) {
        z_order_.erase(it);
    }
    z_order_.push_back(id);
}

Context::Interaction Context::interact(uint32_t id, const Rect& rect) {
    Interaction ix;
    const PanelFrame& panel = panel_stack_.back();
    const Vec2 mouse = input_.mouse_pos();
    const bool in_panel = panel.is_root || panel.body.contains(mouse);
    ix.hovered = in_panel && rect.contains(mouse) && !panel_obscured(panel.id, mouse) &&
                 dragging_panel_ == 0;

    if (ix.hovered && input_.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
        active_id_ = id;
        focus_id_ = id;
        if (!panel.is_root) {
            bump_z_order(panel.id);
        }
    }
    ix.held = active_id_ == id && input_.mouse_down(PRISM_MOUSE_BUTTON_LEFT);
    ix.clicked = active_id_ == id && input_.mouse_released(PRISM_MOUSE_BUTTON_LEFT) &&
                 ix.hovered;
    if (active_id_ == id && input_.mouse_released(PRISM_MOUSE_BUTTON_LEFT)) {
        active_id_ = 0;
    }
    last_item_hovered_ = ix.hovered;
    last_item_active_ = ix.held;
    return ix;
}

float Context::anim_toward(uint32_t id, bool target, float speed_scale) {
    float& v = anim_[id];
    const float goal = target ? 1.0f : 0.0f;
    const float step = theme_.animation_speed * speed_scale * dt_;
    if (v < goal) {
        v = std::min(goal, v + step);
    } else if (v > goal) {
        v = std::max(goal, v - step);
    }
    return v;
}

Vec2 Context::text_size(const char* text, const char* text_end) const {
    return font_->measure(text, text_end);
}

// -------------------------------------------------------------- panels ----

void Context::set_next_window_pos(Vec2 pos) {
    has_next_pos_ = true;
    next_pos_ = pos;
}

void Context::set_next_window_size(Vec2 size) {
    has_next_size_ = true;
    next_size_ = size;
}

bool Context::begin_panel(const char* title) {
    const uint32_t id = hash_string(title ? title : "");
    PanelPersist& ps = panels_[id];
    if (has_next_pos_) {
        ps.pos = next_pos_;
        has_next_pos_ = false;
    }
    if (has_next_size_) {
        ps.size = next_size_;
        has_next_size_ = false;
    }
    bump_z_order(id);

    const Vec2 size = ps.size.x > 0.0f && ps.size.y > 0.0f ? ps.size : ps.auto_size;
    Rect rect{ps.pos.x, ps.pos.y, size.x, size.y};

    // Title-bar dragging.
    const Vec2 mouse = input_.mouse_pos();
    const Rect title_rect{rect.x, rect.y, rect.width, theme_.title_bar_height};
    if (dragging_panel_ == id) {
        if (input_.mouse_down(PRISM_MOUSE_BUTTON_LEFT)) {
            ps.pos = mouse - ps.drag_offset;
            rect.x = ps.pos.x;
            rect.y = ps.pos.y;
        } else {
            dragging_panel_ = 0;
        }
    } else if (!panel_obscured(id, mouse) && title_rect.contains(mouse) &&
               input_.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT) && active_id_ == 0) {
        dragging_panel_ = id;
        ps.drag_offset = mouse - ps.pos;
        active_id_ = id;
    }
    if (active_id_ == id && input_.mouse_released(PRISM_MOUSE_BUTTON_LEFT)) {
        active_id_ = 0;
    }

    const bool focused = !z_order_.empty() && z_order_.back() == id;
    hovered_panel_id_ = panel_obscured(id, mouse) ? 0 : id;

    ui::Painter painter(draw_, *font_, theme_);
    painter.panel_background(rect, title, focused);

    PanelFrame frame;
    frame.id = id;
    frame.rect = rect;
    frame.body = Rect{rect.x + 1.0f, rect.y + theme_.title_bar_height, rect.width - 2.0f,
                      rect.height - theme_.title_bar_height - 1.0f};
    frame.cursor = {frame.body.x + theme_.window_padding_x,
                    frame.body.y + theme_.window_padding_y};
    frame.content_min = frame.cursor;
    frame.content_max = frame.cursor;
    panel_stack_.push_back(frame);

    draw_.push_clip_rect(frame.body);
    return true;
}

void Context::end_panel() {
    if (panel_stack_.size() <= 1) {
        PRISM_LOG_WARN("end_panel without matching begin_panel");
        return;
    }
    const PanelFrame frame = panel_stack_.back();
    panel_stack_.pop_back();
    draw_.pop_clip_rect();

    auto it = panels_.find(frame.id);
    if (it != panels_.end()) {
        PanelPersist& ps = it->second;
        if (!(ps.size.x > 0.0f && ps.size.y > 0.0f)) {
            // Auto-size for next frame from this frame's content.
            const float w = std::max(160.0f, frame.content_max.x - frame.body.x +
                                                 theme_.window_padding_x);
            const float h = std::max(theme_.title_bar_height + 24.0f,
                                     frame.content_max.y - frame.body.y +
                                         theme_.window_padding_y);
            ps.auto_size = {w + 2.0f, h + theme_.title_bar_height};
        }
    }
}

// ------------------------------------------------------------- widgets ----

void Context::text(const char* str) {
    text_colored(theme_.text, str);
}

void Context::text_colored(Color color, const char* str) {
    if (!str) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const Vec2 size = text_size(str);
    const Rect rect{panel.cursor.x, panel.cursor.y, size.x, size.y};
    ui::Painter painter(draw_, *font_, theme_);
    painter.text({rect.x, rect.y}, str, nullptr, color);
    advance_after_item(rect);
}

bool Context::button_sized(const char* label, Vec2 size) {
    PanelFrame& panel = panel_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    Vec2 text_sz = text_size(b, e);
    float w = size.x > 0.0f ? size.x : std::max(88.0f, text_sz.x + 34.0f);
    float h = size.y > 0.0f ? size.y : theme_.item_height;
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    ui::Painter painter(draw_, *font_, theme_);
    painter.button(rect, label, ix.hovered, ix.held,
                   anim_toward(id * 2654435761u + 1u, ix.hovered),
                   anim_toward(id * 2654435761u + 2u, ix.held, 1.6f));
    advance_after_item(rect);
    return ix.clicked;
}

bool Context::button(const char* label) {
    return button_sized(label, {});
}

bool Context::checkbox(const char* label, bool* value) {
    if (!value) {
        return false;
    }
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    bool changed = false;
    if (ix.clicked) {
        *value = !*value;
        changed = true;
    }

    ui::Painter painter(draw_, *font_, theme_);
    // Label left, box right.
    const float box_size = 18.0f;
    const Rect box{rect.x + rect.width - box_size, rect.y + (h - box_size) * 0.5f, box_size,
                   box_size};
    const Vec2 ts = text_size(b, e);
    painter.text({rect.x, rect.y + (h - ts.y) * 0.5f}, b, e, theme_.text);
    painter.checkbox_box(box, *value, ix.hovered, ix.held,
                         anim_toward(id * 2654435761u + 3u, *value, 1.8f));
    advance_after_item(rect);
    return changed;
}

bool Context::slider_float(const char* label, float* value, float v_min, float v_max,
                           const char* fmt) {
    if (!value || v_max <= v_min) {
        return false;
    }
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);

    const Vec2 ts = text_size(b, e);
    const float label_w = std::min(ts.x + 4.0f, rect.width * 0.4f);
    const float track_x = rect.x + label_w + theme_.item_spacing_x;
    const Rect track{track_x, rect.y + (h - 18.0f) * 0.5f, rect.x + rect.width - track_x, 18.0f};

    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, track);

    bool changed = false;
    if (ix.held) {
        const float t = clamp((input_.mouse_pos().x - track.x) / std::max(track.width, 1.0f),
                              0.0f, 1.0f);
        const float nv = v_min + (v_max - v_min) * t;
        if (nv != *value) {
            *value = nv;
            changed = true;
        }
    }

    const float fraction = clamp((*value - v_min) / (v_max - v_min), 0.0f, 1.0f);
    char buf[64];
    std::snprintf(buf, sizeof(buf), fmt ? fmt : "%.2f", *value);

    ui::Painter painter(draw_, *font_, theme_);
    painter.text({rect.x, rect.y + (h - ts.y) * 0.5f}, b, e, theme_.text);
    painter.slider_track(track, fraction, buf, ix.hovered, ix.held,
                         anim_toward(id * 2654435761u + 4u, ix.hovered),
                         anim_toward(id * 2654435761u + 5u, ix.held, 1.6f));
    advance_after_item(rect);
    return changed;
}

bool Context::input_text(const char* label, char* buf, size_t buf_size) {
    if (!buf || buf_size == 0) {
        return false;
    }
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);

    const Vec2 ts = text_size(b, e);
    const float label_w = std::min(ts.x + 4.0f, rect.width * 0.3f);
    const float frame_x = rect.x + label_w + theme_.item_spacing_x;
    const Rect frame{frame_x, rect.y, rect.x + rect.width - frame_x, h};

    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, frame);
    TextEditState& state = text_states_[id];

    size_t len = std::strlen(buf);
    state.caret = std::min(state.caret, len);

    bool changed = false;
    // Keyboard focus persists after the mouse is released (unlike button
    // activation, which ends on release).
    const bool active = focus_id_ == id;
    if (ix.clicked) {
        // Place caret at the clicked position.
        const float text_x = frame.x + 8.0f;
        state.caret = font_->caret_index_at_x(buf, buf + len, input_.mouse_pos().x - text_x);
    }
    if (active) {
        const std::string& typed = input_.text_input();
        if (!typed.empty()) {
            if (len + typed.size() < buf_size) {
                std::memmove(buf + state.caret + typed.size(), buf + state.caret,
                             len - state.caret + 1);
                std::memcpy(buf + state.caret, typed.data(), typed.size());
                state.caret += typed.size();
                changed = true;
            }
        }
        if (input_.key_pressed(PRISM_KEY_LEFT)) {
            state.caret = utf8_prev(buf, state.caret);
        }
        if (input_.key_pressed(PRISM_KEY_RIGHT)) {
            state.caret = utf8_next_boundary(buf, len, state.caret);
        }
        if (input_.key_pressed(PRISM_KEY_HOME)) {
            state.caret = 0;
        }
        if (input_.key_pressed(PRISM_KEY_END)) {
            state.caret = len;
        }
        if (input_.key_pressed(PRISM_KEY_BACKSPACE) && state.caret > 0) {
            const size_t prev = utf8_prev(buf, state.caret);
            std::memmove(buf + prev, buf + state.caret, len - state.caret + 1);
            state.caret = prev;
            changed = true;
        }
        if (input_.key_pressed(PRISM_KEY_DELETE) && state.caret < len) {
            const size_t next = utf8_next_boundary(buf, len, state.caret);
            std::memmove(buf + state.caret, buf + next, len - next + 1);
            changed = true;
        }
    }

    ui::Painter painter(draw_, *font_, theme_);
    painter.text({rect.x, rect.y + (h - ts.y) * 0.5f}, b, e, theme_.text);
    painter.input_frame(frame, buf, buf + std::strlen(buf), state.caret, active,
                        anim_toward(id * 2654435761u + 6u, active, 1.4f));
    advance_after_item(rect);
    return changed;
}

void Context::progress_bar(float fraction, float width, const char* overlay_text) {
    PanelFrame& panel = panel_stack_.back();
    const float h = 14.0f;
    const float w = width > 0.0f ? std::min(width, content_width()) : content_width();
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    ui::Painter painter(draw_, *font_, theme_);
    painter.progress_bar(rect, fraction, overlay_text);
    advance_after_item(rect);
}

void Context::separator() {
    PanelFrame& panel = panel_stack_.back();
    const Rect rect{panel.cursor.x, panel.cursor.y, content_width(),
                    theme_.separator_thickness + theme_.item_spacing_y * 0.5f};
    ui::Painter painter(draw_, *font_, theme_);
    painter.separator(rect);
    advance_after_item(rect);
}

void Context::same_line(float spacing) {
    PanelFrame& panel = panel_stack_.back();
    const float gap = spacing >= 0.0f ? spacing : theme_.item_spacing_x;
    panel.cursor.y = panel.last_item.y;
    panel.cursor.x = panel.last_item.x + panel.last_item.width + gap;
}

void Context::spacing() {
    PanelFrame& panel = panel_stack_.back();
    panel.cursor.y += theme_.item_spacing_y;
}

// ------------------------------------------------------------- output ----

void Context::render_software(uint8_t* rgba, int width, int height, int stride) const {
    sw::RenderTarget target{rgba, width, height, stride};
    // Logical draw-list units -> device pixels of the target buffer.
    const float scale = frame_.display_width > 0.0f
                            ? float(width) / frame_.display_width
                            : raster_scale_;
    sw::render(draw_, font_->atlas_pixels(), font_->atlas_width(), font_->atlas_height(),
               target, theme_.window_bg, scale);
}

} // namespace prism::im
