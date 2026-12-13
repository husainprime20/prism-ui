// engine/widgets/immediate.cpp
#include "engine/widgets/immediate.h"

#include <algorithm>
#include <cctype>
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

Color mix(Color a, Color b, float t) {
    t = clamp(t, 0.0f, 1.0f);
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t,
            a.a + (b.a - a.a) * t};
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
    overlay_.reset(draw_.clip_rect());
    ui_time_ += double(dt_);

    // Persistent root panel covering the display (for widgets outside a
    // titled panel).
    panel_stack_.clear();
    PanelFrame root;
    root.id = 0;
    root.is_root = true;
    root.rect = draw_.clip_rect();
    root.body = root.rect;
    root.cursor = {0.0f, 0.0f};
    root.line_x = theme_.window_padding_x;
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
    while (!scroll_stack_.empty()) {
        PRISM_LOG_WARN("end_frame: scroll region not ended; auto-ending");
        end_scroll();
    }
    panel_stack_.clear();
    draw_tooltip();
    draw_toasts();
    draw_.append(overlay_); // overlays always draw on top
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
    // Honors set_cursor(): the row starts at the cursor and spans to the
    // content's right edge (in normal flow the cursor sits at the padding).
    const float right_edge = p.body.x + p.body.width - theme_.window_padding_x;
    return {p.cursor.x, p.cursor.y, std::max(0.0f, right_edge - p.cursor.x), height};
}

void Context::advance_after_item(const Rect& rect) {
    PanelFrame& p = panel_stack_.back();
    p.last_item = rect;
    last_item_rect_ = rect;
    p.content_max.x = std::max(p.content_max.x, rect.x + rect.width);
    p.content_max.y = std::max(p.content_max.y, rect.y + rect.height);
    p.cursor.x = p.line_x;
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
    frame.line_x = frame.cursor.x;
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

bool Context::invisible_button(const char* str_id, Vec2 size) {
    PanelFrame& panel = panel_stack_.back();
    const float w = size.x > 0.0f ? size.x : content_width();
    const float h = size.y > 0.0f ? size.y : theme_.item_height;
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    const Interaction ix = interact(item_id(str_id), rect);
    advance_after_item(rect);
    return ix.clicked;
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
    return slider_float_sized(label, value, v_min, v_max, 0.0f, fmt);
}

bool Context::slider_float_sized(const char* label, float* value, float v_min,
                                 float v_max, float width, const char* fmt) {
    if (!value || v_max <= v_min) {
        return false;
    }
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    PanelFrame& panel = panel_stack_.back();
    const Rect rect = width > 0.0f
                          ? Rect{panel.cursor.x, panel.cursor.y, width, h}
                          : row_rect(h);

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

// ------------------------------------------------------ v3: structure -----

bool Context::begin_scroll(const char* str_id, float height) {
    PanelFrame& panel = panel_stack_.back();
    const uint32_t id = item_id(str_id);
    ScrollState& st = scrolls_[id];
    const float right_edge =
        panel.body.x + panel.body.width - theme_.window_padding_x;
    const float w = std::max(40.0f, right_edge - panel.cursor.x);
    const Rect view{panel.cursor.x, panel.cursor.y, w, std::max(40.0f, height)};
    st.view_h = view.height;

    // Wheel over the view adjusts the target; offset follows with smoothing.
    const Vec2 mouse = input_.mouse_pos();
    st.hovering = view.contains(mouse);
    if (st.hovering) {
        const float wheel = input_.scroll_delta().y;
        if (wheel != 0.0f) {
            st.target -= wheel * 48.0f;
        }
    }
    const float max_scroll = std::max(0.0f, st.content_h - st.view_h);
    st.target = clamp(st.target, 0.0f, max_scroll);
    const float k = 1.0f - std::exp(-dt_ * 16.0f); // frame-rate independent ease
    st.offset += (st.target - st.offset) * k;
    if (std::fabs(st.target - st.offset) < 0.05f) {
        st.offset = st.target;
    }

    ui::Painter painter(draw_, *font_, theme_);
    painter.popup_frame(view, 1.0f);
    draw_.push_clip_rect(view.expand(-1.0f));

    ScrollFrame frame;
    frame.id = id;
    frame.saved_cursor = panel.cursor;
    frame.saved_line_x = panel.line_x;
    frame.view = view;
    scroll_stack_.push_back(frame);
    panel.cursor = {view.x + theme_.window_padding_x * 0.5f,
                    view.y + 6.0f - st.offset};
    panel.line_x = panel.cursor.x;
    return true;
}

void Context::end_scroll() {
    if (scroll_stack_.empty()) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const ScrollFrame frame = scroll_stack_.back();
    scroll_stack_.pop_back();
    ScrollState& st = scrolls_[frame.id];
    // Content height: how far the cursor traveled (undo the applied offset).
    st.content_h = (panel.cursor.y - (frame.view.y + 6.0f - st.offset)) + 12.0f;
    draw_.pop_clip_rect();

    // Animated scrollbar on the right edge.
    const float max_scroll = std::max(0.0f, st.content_h - st.view_h);
    if (max_scroll > 0.5f) {
        const Rect track{frame.view.x + frame.view.width - 9.0f, frame.view.y + 4.0f, 5.0f,
                         frame.view.height - 8.0f};
        const float thumb_frac = st.view_h / st.content_h;
        const float thumb_pos = st.offset / max_scroll;
        ui::Painter painter(draw_, *font_, theme_);
        const float hover_t =
            anim_toward(frame.id * 2654435761u + 7u, st.hovering, 2.2f);
        Color track_bg = theme_.frame_bg;
        track_bg.a *= 0.45f + 0.55f * hover_t;
        painter.scrollbar(track, thumb_pos, thumb_frac, hover_t);
    }

    panel.cursor = frame.saved_cursor;
    panel.line_x = frame.saved_line_x;
    Rect done{frame.view.x, frame.view.y, frame.view.width, frame.view.height};
    advance_after_item(done);
}

bool Context::collapsing(const char* label, bool* open) {
    if (!open) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height + 4.0f;
    const Rect rect = row_rect(h);
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    if (ix.clicked) {
        *open = !*open;
    }
    const float open_t = anim_toward(id * 2654435761u + 3u, *open, 1.4f);
    const float hover_t = anim_toward(id * 2654435761u + 1u, ix.hovered);

    ui::Painter painter(draw_, *font_, theme_);
    // Hover background.
    if (hover_t > 0.002f) {
        Color bg = theme_.frame_bg_hovered;
        bg.a *= hover_t * 0.6f;
        draw_.add_rect_filled(rect, bg, theme_.frame_rounding);
    }
    // Chevron crossfade: right (closed) -> down (open).
    const Vec2 c{rect.x + 14.0f, rect.y + rect.height * 0.5f};
    Color chev = mix(theme_.text_dim, theme_.text, hover_t);
    chev.a *= (1.0f - open_t);
    painter.chevron(c, 9.0f, false, chev);
    Color chev2 = mix(theme_.text_dim, theme_.text, hover_t);
    chev2.a *= open_t;
    painter.chevron(c, 9.0f, true, chev2);
    painter.text({rect.x + 30.0f, rect.y + (rect.height - font_->line_height()) * 0.5f},
                 b, e, mix(theme_.text, theme_.text, hover_t));

    advance_after_item(rect);
    return *open;
}

bool Context::begin_tabs(const char* str_id) {
    PanelFrame& panel = panel_stack_.back();
    const uint32_t id = item_id(str_id);
    tabs_[id]; // ensure state
    tab_stack_.push_back({id, panel.cursor.x, panel.cursor.y, 0.0f, 0.0f, 0.0f, 0});
    return true;
}

bool Context::tab(const char* label, bool* selected) {
    if (tab_stack_.empty() || !selected) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    TabFrame& tf = tab_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const Vec2 sz = text_size(b, e);
    const float w = sz.x + 36.0f;
    const float h = theme_.item_height + 6.0f;
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    TabState& ts = tabs_[tf.id];
    const int idx = tab_stack_.back().next_index++;
    bool changed = false;
    if (ix.clicked) {
        *selected = true;
        ts.selected_index = idx;
        changed = true;
    } else if (ts.selected_index >= 0 && ts.selected_index != idx) {
        // Enforce exclusivity: after the user has clicked once, only the
        // clicked tab stays selected (heals one frame after sibling clicks).
        *selected = false;
    }
    ui::Painter painter(draw_, *font_, theme_);
    painter.tab_button(rect, b, *selected,
                       anim_toward(id * 2654435761u + 1u, ix.hovered),
                       anim_toward(id * 2654435761u + 2u, *selected, 1.5f));
    if (*selected) {
        tf.target_x = rect.x;
        tf.target_w = rect.width;
    }
    panel.cursor.x += w + 4.0f;
    tf.row_w += w + 4.0f;
    return changed;
}

void Context::end_tabs() {
    if (tab_stack_.empty()) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const TabFrame tf = tab_stack_.back();
    tab_stack_.pop_back();
    TabState& ts = tabs_[tf.id];

    // Animated indicator sliding between tabs.
    const float k = 1.0f - std::exp(-dt_ * 18.0f);
    ts.indicator_x += (tf.target_x - ts.indicator_x) * k;
    ts.indicator_w += (tf.target_w - ts.indicator_w) * k;
    if (ts.indicator_w < 1.0f) {
        ts.indicator_x = tf.target_x;
        ts.indicator_w = tf.target_w;
    }
    ui::Painter painter(draw_, *font_, theme_);
    if (ts.indicator_w > 1.0f) {
        painter.tab_indicator({ts.indicator_x, tf.start_y + theme_.item_height + 2.0f,
                               ts.indicator_w, 3.0f},
                              1.0f);
    }
    // Hairline under the whole tab row.
    draw_.add_line({tf.start_x, tf.start_y + theme_.item_height + 5.0f},
                   {tf.start_x + std::max(tf.row_w, content_width()),
                    tf.start_y + theme_.item_height + 5.0f},
                   theme_.separator, 1.0f);
    panel.cursor.x = panel.body.x + theme_.window_padding_x;
    panel.cursor.y = tf.start_y + theme_.item_height + 12.0f;
}

bool Context::radio(const char* label, bool* active) {
    if (!active) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    bool changed = false;
    if (ix.clicked && !*active) {
        *active = true;
        changed = true;
    }
    ui::Painter painter(draw_, *font_, theme_);
    const Rect box{rect.x, rect.y + (rect.height - 18.0f) * 0.5f, 18.0f, 18.0f};
    painter.radio_dot(box, *active,
                      anim_toward(id * 2654435761u + 4u, *active, 1.5f));
    painter.text({rect.x + 28.0f, rect.y + (rect.height - font_->line_height()) * 0.5f},
                 b, e, *active ? theme_.text : theme_.text_dim);
    advance_after_item(rect);
    return changed;
}

bool Context::combo(const char* label, const char* const* items, int count,
                    int* current) {
    if (!items || count <= 0 || !current) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const uint32_t id = item_id(label);
    ComboState& state = combos_[id];

    // Label on the left half, selector on the right half.
    const Rect full = row_rect(h);
    const float label_w = full.width * 0.42f;
    const Rect box{full.x + label_w, full.y, full.width - label_w, h};
    ui::Painter painter(draw_, *font_, theme_);
    painter.text({full.x, full.y + (h - font_->line_height()) * 0.5f}, b, e,
                 theme_.text_dim);

    const Interaction ix = interact(id, box);
    bool changed = false;
    if (!state.open) {
        painter.input_frame(box, *current >= 0 && *current < count ? items[*current] : "",
                            nullptr, 0, false);
        painter.chevron({box.x + box.width - 16.0f, box.y + h * 0.5f}, 8.0f, true,
                        theme_.text_dim);
        if (ix.clicked) {
            state.open = true;
        }
    } else {
        painter.input_frame(box, *current >= 0 && *current < count ? items[*current] : "",
                            nullptr, 0, true);
        painter.chevron({box.x + box.width - 16.0f, box.y + h * 0.5f}, 8.0f, false,
                        theme_.text);

        // Dropdown list: drawn in the overlay so it floats above everything.
        const float row_h = 26.0f;
        const float list_h = std::min(float(count) * row_h + 8.0f, 232.0f);
        const Rect popup{box.x, box.y + h + 3.0f, box.width, list_h};
        ui::Painter op(overlay_, *font_, theme_);
        op.popup_frame(popup, 1.0f);
        const Vec2 mouse = input_.mouse_pos();
        bool clicked_inside = false;
        for (int i = 0; i < count; ++i) {
            const Rect row{popup.x + 4.0f, popup.y + 4.0f + float(i) * row_h,
                           popup.width - 8.0f, row_h};
            if (i > 0 && row.y + row.height > popup.y + popup.height - 2.0f) {
                break; // cap (scrollable dropdowns come with scroll widgets)
            }
            const bool row_hover = row.contains(mouse);
            if (row_hover && (i != *current)) {
                Color bg = theme_.frame_bg_hovered;
                bg.a *= 0.8f;
                overlay_.add_rect_filled(row, bg, 4.0f);
            }
            if (i == *current) {
                Color bg = theme_.accent;
                bg.a *= 0.18f;
                overlay_.add_rect_filled(row, bg, 4.0f);
            }
            op.text({row.x + 10.0f, row.y + (row_h - font_->line_height()) * 0.5f},
                    items[i], nullptr,
                    i == *current ? theme_.text : theme_.text_dim);
            if (row_hover && input_.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
                *current = i;
                changed = true;
                clicked_inside = true;
            }
        }
        if (clicked_inside ||
            (input_.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT) && !popup.contains(mouse) &&
             !box.contains(mouse))) {
            state.open = false;
        }
    }
    advance_after_item(full);
    return changed;
}

// ------------------------------------------------------- v3: overlays -----

void Context::tooltip(const char* text) {
    if (!text) {
        return;
    }
    ui::Painter op(overlay_, *font_, theme_);
    const Vec2 sz = font_->measure(text);
    const Vec2 mouse = input_.mouse_pos();
    const Rect r{mouse.x + 16.0f, mouse.y + 20.0f, sz.x + 20.0f, sz.y + 12.0f};
    op.popup_frame(r, 1.0f);
    op.text({r.x + 10.0f, r.y + 6.0f}, text, nullptr, theme_.text);
}

void Context::set_item_tooltip(const char* text) {
    if (!text || !last_item_hovered_) {
        return;
    }
    const uint32_t id = last_item_rect_.x == 0.0f && last_item_rect_.y == 0.0f
                            ? 1u
                            : uint32_t(last_item_rect_.x * 7.31f + last_item_rect_.y * 13.7f);
    if (tooltip_item_id_ != id) {
        tooltip_item_id_ = id;
        tooltip_hover_start_ = ui_time_;
    }
    tooltip_text_ = text;
}

void Context::draw_tooltip() {
    if (tooltip_text_.empty() || tooltip_item_id_ == 0) {
        return;
    }
    if (ui_time_ - tooltip_hover_start_ < 0.45) {
        return; // hover delay
    }
    if (!last_item_hovered_) {
        tooltip_text_.clear();
        tooltip_item_id_ = 0;
        return;
    }
    ui::Painter op(overlay_, *font_, theme_);
    const Vec2 sz = font_->measure(tooltip_text_.c_str());
    const Vec2 mouse = input_.mouse_pos();
    const Rect r{mouse.x + 16.0f, mouse.y + 20.0f, sz.x + 20.0f, sz.y + 12.0f};
    op.popup_frame(r, 1.0f);
    op.text({r.x + 10.0f, r.y + 6.0f}, tooltip_text_.c_str(), nullptr, theme_.text);
}

void Context::toast(int kind, const char* message) {
    if (!message) {
        return;
    }
    ToastItem item;
    item.kind = clamp(kind, 0, 3);
    item.message = message;
    item.start = ui_time_;
    toasts_.push_back(item);
    if (toasts_.size() > 6) {
        toasts_.erase(toasts_.begin());
    }
}

void Context::draw_toasts() {
    if (toasts_.empty()) {
        return;
    }
    ui::Painter op(overlay_, *font_, theme_);
    const float x = frame_.display_width - 356.0f;
    float y = 18.0f;
    size_t shown = 0;
    for (size_t i = 0; i < toasts_.size();) {
        ToastItem& t = toasts_[i];
        const double age = ui_time_ - t.start;
        if (age > 3.8) {
            toasts_.erase(toasts_.begin() + long(i));
            continue;
        }
        // Slide in from the right (0.32s), fade out at the end.
        const float in_t = ease_out_cubic(float(std::min(age / 0.32, 1.0)));
        const float out_a = age > 3.2 ? float(1.0 - (age - 3.2) / 0.6) : 1.0f;
        const float slide = (1.0f - in_t) * 64.0f;
        const Rect r{x + slide, y, 338.0f, 46.0f};
        op.toast_card(r, t.kind, t.message.c_str(), clamp(out_a, 0.0f, 1.0f));
        y += 54.0f;
        if (++shown >= 4) {
            break;
        }
        ++i;
    }
}

bool Context::begin_modal(const char* title) {
    if (modal_id_ != 0) {
        return false; // one modal at a time
    }
    const uint32_t id = item_id(title ? title : "##modal");
    modal_id_ = id;

    // Dim layer.
    overlay_.add_rect_filled(draw_.clip_rect(), Color{0.0f, 0.0f, 0.0f, 0.45f}, 0.0f);

    // Cached auto-height (one-frame lag, standard immediate-mode trick).
    float& cached_h = modal_heights_[id];
    if (cached_h < 80.0f) {
        cached_h = 220.0f;
    }
    const float w = std::min(460.0f, frame_.display_width - 60.0f);
    const Rect card{(frame_.display_width - w) * 0.5f,
                    (frame_.display_height - cached_h) * 0.5f, w, cached_h};
    ui::Painter op(overlay_, *font_, theme_);
    op.popup_frame(card, 1.0f);
    // Title bar.
    if (title && *title) {
        const Vec2 ts = font_->measure(title);
        op.text({card.x + 20.0f, card.y + 16.0f}, title, nullptr, theme_.text);
        draw_.add_line({card.x + 20.0f, card.y + 20.0f + ts.y},
                       {card.x + card.width - 20.0f, card.y + 20.0f + ts.y},
                       theme_.separator, 1.0f);
    }

    // Content panel inside the card.
    PanelFrame p;
    p.id = id;
    p.rect = card;
    p.body = card.expand(-20.0f);
    p.body.y += title && *title ? 36.0f : 8.0f;
    p.body.height -= title && *title ? 56.0f : 28.0f;
    p.cursor = {p.body.x, p.body.y + 10.0f};
    p.content_min = p.cursor;
    p.content_max = p.cursor;
    p.line_x = p.cursor.x;
    p.is_root = true; // no panel chrome; card is already painted
    panel_stack_.push_back(p);
    return true;
}

void Context::end_modal() {
    if (modal_id_ == 0 || panel_stack_.empty()) {
        return;
    }
    const PanelFrame p = panel_stack_.back();
    panel_stack_.pop_back();
    float& cached_h = modal_heights_[p.id];
    const float content_h = (p.content_max.y - p.rect.y) + 44.0f;
    cached_h = clamp(content_h, 140.0f, frame_.display_height - 40.0f);
    modal_id_ = 0;
}

// ---------------------------------------------------- v3: visualization --

void Context::sparkline(const float* values, int count, float width, float height) {
    PanelFrame& panel = panel_stack_.back();
    const float w = width > 0.0f ? width : content_width();
    const Rect rect{panel.cursor.x, panel.cursor.y, w, height};
    float max_v = 0.0f;
    for (int i = 0; i < count; ++i) {
        max_v = std::max(max_v, values[i]);
    }
    ui::Painter painter(draw_, *font_, theme_);
    Color line_c = theme_.accent;
    Color fill_c = theme_.accent;
    fill_c.a *= 0.14f;
    painter.sparkline(rect, values, count, max_v * 1.15f + 0.001f, line_c, fill_c);
    advance_after_item(rect);
}

void Context::ring_gauge(float fraction, float size, const char* caption,
                         const char* value_text) {
    PanelFrame& panel = panel_stack_.back();
    const Rect rect{panel.cursor.x, panel.cursor.y, size, size + 18.0f};
    ui::Painter painter(draw_, *font_, theme_);
    painter.ring_gauge(rect, fraction, caption, value_text);
    advance_after_item(rect);
}

void Context::metric(const char* label, const char* value, const char* unit,
                     float width) {
    PanelFrame& panel = panel_stack_.back();
    const float w = width > 0.0f ? width
                                 : (content_width() - theme_.item_spacing_x) * 0.5f;
    const Rect rect{panel.cursor.x, panel.cursor.y, std::max(120.0f, w), 72.0f};
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);
    ui::Painter painter(draw_, *font_, theme_);
    painter.metric_card(rect, label, value, unit,
                        anim_toward(id * 2654435761u + 5u, ix.hovered, 2.0f));
    advance_after_item(rect);
}

// ------------------------------------------------------ v3: typography ---

void Context::heading(const char* text) {
    if (!text) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const Vec2 size = text_size(text);
    const Rect rect{panel.cursor.x, panel.cursor.y, size.x, size.y + 4.0f};
    draw_.add_text(*font_, {rect.x, rect.y}, theme_.text, text, nullptr, 0.4f);
    advance_after_item(rect);
}

void Context::micro(const char* text) {
    if (!text) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    // Tracked small caps: uppercase + tracking.
    std::string up;
    for (const char* p = text; *p; ++p) {
        up += char(std::toupper((unsigned char)*p));
    }
    const Vec2 size = font_->measure(up.c_str());
    const Rect rect{panel.cursor.x, panel.cursor.y, size.x + float(up.size()) * 1.2f,
                    size.y};
    draw_.add_text(*font_, {rect.x, rect.y}, theme_.text_dim, up.c_str(), nullptr, 1.2f);
    advance_after_item(rect);
}

void Context::text_wrapped(const char* text, float wrap_width) {
    if (!text) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const float wrap = wrap_width > 0.0f ? wrap_width : content_width();
    const char* p = text;
    float y = panel.cursor.y;
    float max_x = 0.0f;
    std::string line;
    auto flush = [&](const char* begin, const char* end) {
        const Vec2 sz = font_->measure(begin, end);
        draw_.add_text(*font_, {panel.cursor.x, y}, theme_.text, begin, end);
        y += font_->line_height();
        max_x = std::max(max_x, sz.x);
    };
    const char* word_start = p;
    const char* line_start = p;
    for (;;) {
        if (*p == '\n' || *p == '\0') {
            flush(line_start, p);
            line_start = p + 1;
            word_start = line_start;
            if (*p == '\0') {
                break;
            }
            ++p;
            continue;
        }
        if (*p == ' ') {
            const Vec2 candidate = font_->measure(line_start, p);
            if (candidate.x > wrap && p > line_start) {
                flush(line_start, word_start > line_start ? word_start : p);
                line_start = word_start > line_start ? word_start : p + 1;
            }
            word_start = p + 1;
        }
        ++p;
    }
    const Rect rect{panel.cursor.x, panel.cursor.y, wrap, y - panel.cursor.y};
    advance_after_item(rect);
}

// ------------------------------------------------- v3: layout & canvas ---

void Context::set_cursor(Vec2 pos) {
    PanelFrame& p = panel_stack_.back();
    if (pos.y != p.cursor.y) {
        p.line_x = pos.x; // new line: remember its column start
    }
    p.cursor = pos;
}

Vec2 Context::get_cursor() const {
    return panel_stack_.back().cursor;
}

void Context::dummy(Vec2 size) {
    PanelFrame& panel = panel_stack_.back();
    const Rect rect{panel.cursor.x, panel.cursor.y, std::max(0.0f, size.x),
                    std::max(0.0f, size.y)};
    advance_after_item(rect);
}

void Context::canvas_rect_filled(const Rect& rect, Color color, float rounding) {
    draw_.add_rect_filled(rect, color, rounding);
}

void Context::canvas_rect_gradient(const Rect& rect, Color top, Color bottom,
                                   float rounding) {
    draw_.add_rect_filled_gradient(rect, top, bottom, rounding);
}

void Context::canvas_rect(const Rect& rect, Color color, float rounding, float thickness) {
    draw_.add_rect(rect, color, rounding, thickness);
}

void Context::canvas_line(Vec2 a, Vec2 b, Color color, float thickness) {
    draw_.add_line(a, b, color, thickness);
}

void Context::canvas_text(Vec2 pos, const char* text, Color color, float scale) {
    if (text) {
        draw_.add_text(*font_, pos, color, text, nullptr, 0.0f, scale);
    }
}

void Context::canvas_circle_filled(Vec2 center, float radius, Color color) {
    draw_.add_circle_filled(center, radius, color);
}

void Context::canvas_circle(Vec2 center, float radius, Color color, float thickness) {
    draw_.add_circle(center, radius, color, 32, thickness);
}

void Context::canvas_arc(Vec2 center, float radius, float angle_min, float angle_max,
                         Color color, float thickness) {
    draw_.add_arc(center, radius, angle_min, angle_max, color, 32, thickness);
}

void Context::text_scaled(const char* text, float scale) {
    if (!text) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    const Vec2 size = font_->measure(text, nullptr, scale);
    const Rect rect{panel.cursor.x, panel.cursor.y, size.x, size.y};
    draw_.add_text(*font_, {rect.x, rect.y}, theme_.text, text, nullptr, 0.0f, scale);
    advance_after_item(rect);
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
