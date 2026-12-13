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

void Context::draw_menu_popups() {
    if (!menu_bg_valid_) {
        return;
    }
    const Rect& pr = menu_bg_draw_;
    const float G = theme_.glass;
    if (G > 0.01f && theme_.glass_blur > 0.01f) {
        overlay_.add_glass_panel(pr, theme_.glass_tint, 8.0f,
                                 theme_.glass_blur * G);
    }
    overlay_.add_rect_filled_gradient(pr, theme_.title_bg, theme_.panel_bg, 8.0f);
    overlay_.add_rect_filled(
        pr, Color{theme_.panel_bg.r, theme_.panel_bg.g, theme_.panel_bg.b,
                  G > 0.01f ? 0.78f : 0.92f},
        8.0f);
    if (G > 0.01f) {
        overlay_.add_rect_filled_gradient(
            Rect{pr.x + 1.0f, pr.y + 1.0f, pr.width - 2.0f, pr.height * 0.4f},
            Color{1.0f, 1.0f, 1.0f, 0.10f * theme_.gloss * G},
            Color{1.0f, 1.0f, 1.0f, 0.0f}, 7.0f);
    }
    overlay_.add_rect(pr, theme_.card_border, 8.0f);
    if (G > 0.01f && theme_.glass_edge > 0.01f) {
        overlay_.add_line({pr.x + 9.0f, pr.y + 2.0f},
                          {pr.x + pr.width - 9.0f, pr.y + 2.0f},
                          theme_.edge_light.with_alpha(
                              theme_.edge_light.a * theme_.glass_edge * G),
                          1.6f);
    }
    const float lh = font_ ? font_->line_height() : 14.0f;
    for (const MenuItemDraw& item : menu_draws_) {
        if (item.hovered) {
            overlay_.add_rect_filled(item.rect, theme_.accent, 4.0f);
        }
        const Color tc = item.hovered ? theme_.check_mark : theme_.text;
        overlay_.add_text(*font_,
                          {item.rect.x + 12.0f,
                           item.rect.y + (item.rect.height - lh) * 0.5f},
                          tc, item.label.c_str());
        if (!item.shortcut.empty()) {
            const Vec2 ss = text_size(item.shortcut.c_str());
            overlay_.add_text(
                *font_,
                {item.rect.x + item.rect.width - ss.x - 12.0f,
                 item.rect.y + (item.rect.height - lh) * 0.5f},
                item.hovered ? theme_.check_mark : theme_.text_disabled,
                item.shortcut.c_str());
        }
        if (item.selected) {
            overlay_.add_circle_filled(
                {item.rect.x + 6.0f, item.rect.y + item.rect.height * 0.5f},
                2.5f, tc);
        }
    }
    menu_draws_.clear();
    menu_bg_valid_ = false;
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
    draw_menu_popups(); // dropdowns: topmost but below tooltips/toasts
    draw_tooltip();
    draw_toasts();
    draw_.append(overlay_); // overlays always draw on top
    // Flush post-effect state for the renderers.
    draw_.post_effect_id = post_effect_id_;
    draw_.post_effect_strength = post_effect_strength_;
    draw_.post_effect_time = float(ui_time_);
    draw_.custom_shader = custom_shader_.empty() ? nullptr : custom_shader_.c_str();
    draw_.custom_spirv = custom_spirv_;
    draw_.custom_spirv_size = custom_spirv_size_;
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
    const bool in_popup = menu_popup_rect_.contains(mouse);
    const bool in_panel = panel.is_root || panel.body.contains(mouse) || in_popup;
    ix.hovered = in_panel && rect.contains(mouse) &&
                 (in_popup || !panel_obscured(panel.id, mouse)) &&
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

// ── v4: modern controls ─────────────────────────────────────────────────────

bool Context::toggle(const char* label, bool* value) {
    if (!value) {
        return false;
    }
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);
    const Interaction ix = interact(item_id(label), rect);

    const float tw = theme_.toggle_width;
    const float th = theme_.toggle_height;
    const Rect pill{rect.x + rect.width - tw, rect.y + (h - th) * 0.5f, tw, th};
    const float t = anim_toward(item_id(label), *value);
    const Color track = mix(theme_.toggle_track, theme_.toggle_track_on, t);
    const float G = theme_.glass;
    if (G > 0.01f && t > 0.01f) {
        // Liquid glass: luminous halo behind the engaged track.
        draw_.add_rect_filled(pill.expand(2.5f),
                              theme_.glow.with_alpha(theme_.glow.a * 0.55f * t),
                              th * 0.5f + 2.5f);
    }
    if (G > 0.01f) {
        draw_.add_rect_filled_gradient(
            pill, mix(track, Color{1.0f, 1.0f, 1.0f, 0.13f},
                      0.30f * theme_.gloss),
            track, th * 0.5f);
        // Inset depth: shadow at the top lip, light pooling at the bottom lip.
        const Color& sh = theme_.shadow;
        draw_.add_line({pill.x + th * 0.42f, pill.y + 2.0f},
                       {pill.x + pill.width - th * 0.42f, pill.y + 2.0f},
                       sh.with_alpha(sh.a * 0.5f), 1.4f);
        draw_.add_line({pill.x + th * 0.42f, pill.y + th - 2.0f},
                       {pill.x + pill.width - th * 0.42f, pill.y + th - 2.0f},
                       theme_.edge_light.with_alpha(
                           theme_.edge_light.a * theme_.gloss * 0.45f), 1.2f);
    } else {
        draw_.add_rect_filled(pill, track, th * 0.5f);
    }
    if (t > 0.02f) {
        draw_.add_rect_filled(Rect{pill.x, pill.y + th * 0.5f - th * 0.35f * t,
                                   pill.width * t, th * 0.7f * t},
                              theme_.glow, th * 0.5f);
    }
    const float kr = th * 0.5f - 2.5f;
    const float kx = pill.x + th * 0.5f + (tw - th) * t;
    draw_.add_circle_filled({kx, pill.y + th * 0.5f}, kr, theme_.toggle_knob);
    if (G > 0.01f) {
        // Chrome knob: broad highlight, hot specular dot, bottom bounce light.
        draw_.add_circle_filled({kx - kr * 0.26f, pill.y + th * 0.5f - kr * 0.30f},
                                kr * 0.60f,
                                theme_.edge_light.with_alpha(
                                    theme_.edge_light.a * theme_.gloss * 0.45f), 16);
        draw_.add_circle_filled({kx - kr * 0.28f, pill.y + th * 0.5f - kr * 0.40f},
                                kr * 0.24f,
                                Color{1.0f, 1.0f, 1.0f, 0.85f * theme_.gloss}, 12);
        draw_.add_circle_filled({kx + kr * 0.08f, pill.y + th * 0.5f + kr * 0.52f},
                                kr * 0.34f,
                                theme_.edge_light.with_alpha(
                                    theme_.edge_light.a * theme_.gloss * 0.28f), 12);
    }

    if (label && *label) {
        const char *b, *e;
        std::string storage;
        split_id(label, &b, &e, storage);
        if (e > b) {
            draw_.add_text(*font_, {rect.x, rect.y + (h - font_->line_height()) * 0.5f},
                           theme_.text, b, e);
        }
    }
    if (ix.clicked) {
        *value = !*value;
    }
    advance_after_item(rect);
    return ix.clicked;
}

bool Context::segmented(const char* str_id, const char* const* items, int count,
                        int* current) {
    if (!items || count <= 0 || !current) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const float h = theme_.item_height;
    // Width: natural text widths + padding.
    float total = 0.0f;
    std::vector<float> widths(static_cast<size_t>(count));
    for (int i = 0; i < count; ++i) {
        const Vec2 s = text_size(items[i]);
        widths[static_cast<size_t>(i)] = s.x + 22.0f;
        total += widths[static_cast<size_t>(i)];
    }
    const Rect rect{panel.cursor.x, panel.cursor.y, total, h};
    const float G = theme_.glass;
    if (G > 0.01f) {
        draw_.add_rect_filled_gradient(rect, theme_.frame_bg_hovered,
                                       theme_.frame_bg, theme_.frame_rounding);
        draw_.add_rect(rect, theme_.input_border, theme_.frame_rounding);
    } else {
        draw_.add_rect_filled(rect, theme_.frame_bg, theme_.frame_rounding);
        draw_.add_rect(rect, theme_.input_border, theme_.frame_rounding);
    }

    bool changed = false;
    float x = rect.x;
    for (int i = 0; i < count; ++i) {
        const Rect seg{x, rect.y, widths[static_cast<size_t>(i)], h};
        const bool sel = *current == i;
        const Interaction ix = interact(item_id(str_id) + uint32_t(i) * 7919u, seg);
        if (sel) {
            const Rect inner{seg.x + 2.5f, seg.y + 2.5f, seg.width - 5.0f,
                             seg.height - 5.0f};
            if (G > 0.01f) {
                draw_.add_rect_filled(inner.expand(1.5f),
                                      theme_.glow.with_alpha(theme_.glow.a * 0.5f),
                                      theme_.frame_rounding + 1.5f);
            }
            draw_.add_rect_filled_gradient(inner, theme_.accent_top, theme_.accent,
                                           theme_.frame_rounding - 1.0f);
            if (G > 0.01f) {
                const float rr = theme_.frame_rounding - 1.0f;
                draw_.add_rect_filled_gradient(
                    Rect{inner.x + 1.0f, inner.y + 1.0f, inner.width - 2.0f,
                         inner.height * 0.5f},
                    Color{1.0f, 1.0f, 1.0f, 0.16f * theme_.gloss},
                    Color{1.0f, 1.0f, 1.0f, 0.0f}, rr);
            }
        }
        const Vec2 s = text_size(items[i]);
        draw_.add_text(*font_, {seg.x + (seg.width - s.x) * 0.5f,
                                seg.y + (h - s.y) * 0.5f},
                       sel ? theme_.check_mark : theme_.text_dim, items[i]);
        if (ix.clicked && !sel) {
            *current = i;
            changed = true;
        }
        x += seg.width;
    }
    advance_after_item(rect);
    return changed;
}

bool Context::drag_float(const char* label, float* value, float speed, float v_min,
                         float v_max, const char* fmt) {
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
    const bool held = ix.held;

    float last = widget_aux_.count(id) ? widget_aux_[id] : input_.mouse_pos().x;
    float v = *value;
    if (held) {
        v += (input_.mouse_pos().x - last) * speed;
    }
    widget_aux_[id] = input_.mouse_pos().x;
    if (v_max > v_min) {
        v = std::min(v_max, std::max(v_min, v));
    }
    const bool changed = v != *value;
    *value = v;

    const Color bg = held ? theme_.frame_bg_active
                          : (ix.hovered ? theme_.frame_bg_hovered : theme_.frame_bg);
    draw_.add_rect_filled(rect, bg, theme_.frame_rounding);
    draw_.add_rect(rect, theme_.input_border, theme_.frame_rounding);
    if (e > b) {
        draw_.add_text(*font_, {rect.x + theme_.window_padding_x * 0.6f,
                                rect.y + (h - font_->line_height()) * 0.5f},
                       theme_.text, b, e);
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), fmt ? fmt : "%.3f", double(*value));
    const Vec2 vs = text_size(buf);
    draw_.add_text(*font_, {rect.x + rect.width - vs.x - theme_.window_padding_x * 0.6f,
                            rect.y + (h - vs.y) * 0.5f},
                   held ? theme_.accent : theme_.text_dim, buf);
    advance_after_item(rect);
    return changed;
}

bool Context::slider_int(const char* label, int* value, int v_min, int v_max) {
    if (!value || v_max <= v_min) {
        return false;
    }
    float f = float(*value);
    char fmt[16];
    std::snprintf(fmt, sizeof(fmt), "%%.0f");
    const bool changed = slider_float(label, &f, float(v_min), float(v_max), fmt);
    const int nv = int(std::lround(f));
    if (nv != *value) {
        *value = nv;
        return true;
    }
    return changed;
}

bool Context::slider_vertical(const char* str_id, float* value, float v_min, float v_max,
                              float width, float height, const char* fmt) {
    if (!value || v_max <= v_min) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const float w = width > 0.0f ? width : 22.0f;
    const float h = height > 0.0f ? height : theme_.item_height * 4.0f;
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    const uint32_t id = item_id(str_id);
    const Interaction ix = interact(id, rect);

    float t = (*value - v_min) / (v_max - v_min);
    if (ix.held) {
        t = 1.0f - (input_.mouse_pos().y - rect.y) / h;
        t = std::min(1.0f, std::max(0.0f, t));
        *value = v_min + t * (v_max - v_min);
    }
    draw_.add_rect_filled(rect, theme_.slider_track, theme_.frame_rounding);
    const float fill_h = (rect.height - 6.0f) * t;
    if (fill_h > 0.5f) {
        draw_.add_rect_filled_gradient(
            Rect{rect.x + 3.0f, rect.y + rect.height - 3.0f - fill_h, rect.width - 6.0f,
                 fill_h},
            theme_.accent_top, theme_.accent, theme_.grab_rounding);
    }
    const float gy = rect.y + 3.0f + (rect.height - 6.0f) * (1.0f - t);
    const Rect grab{rect.x - 2.0f, gy - 4.0f, rect.width + 4.0f, 8.0f};
    if (ix.hovered || ix.held) {
        draw_.add_rect_filled(Rect{grab.x - 3.0f, grab.y - 3.0f, grab.width + 6.0f,
                                   grab.height + 6.0f},
                              theme_.glow, 8.0f);
    }
    draw_.add_rect_filled_gradient(grab, theme_.button_top, theme_.button,
                                   theme_.grab_rounding);
    draw_.add_rect(grab, theme_.slider_grab_border, theme_.grab_rounding);
    (void)fmt;
    advance_after_item(rect);
    return ix.held;
}

bool Context::slider_range(const char* label, float* v_lo, float* v_hi, float v_min,
                           float v_max, const char* fmt) {
    if (!v_lo || !v_hi || v_max <= v_min) {
        return false;
    }
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    auto norm = [&](float v) {
        return std::min(1.0f, std::max(0.0f, (v - v_min) / (v_max - v_min)));
    };
    float lo = norm(*v_lo);
    float hi = norm(*v_hi);

    const float track_y = rect.y + h * 0.5f - 2.5f;
    const Rect track{rect.x + 4.0f, track_y, rect.width - 8.0f, 5.0f};
    draw_.add_rect_filled(track, theme_.slider_track, 2.5f);
    draw_.add_rect_filled_gradient(
        Rect{track.x + track.width * lo, track.y, track.width * (hi - lo), track.height},
        theme_.accent_top, theme_.accent, 2.5f);

    const float grab_w = theme_.grab_min_size * 0.65f;
    auto draw_grab = [&](float t, bool hot) {
        const float gx = track.x + track.width * t;
        const Rect g{gx - grab_w * 0.5f, rect.y + h * 0.5f - 8.0f, grab_w, 16.0f};
        if (hot) {
            draw_.add_rect_filled(
                Rect{g.x - 3.0f, g.y - 3.0f, g.width + 6.0f, g.height + 6.0f},
                theme_.glow, 8.0f);
        }
        draw_.add_rect_filled_gradient(g, theme_.button_top, theme_.button,
                                       theme_.grab_rounding);
        draw_.add_rect(g, theme_.slider_grab_border, theme_.grab_rounding);
    };

    // Grab selection: nearest grab on press (held starts on press), sticky.
    const uint32_t aux_id = id ^ 0x9e3779b9u;
    int pick = -1;
    if (ix.held) {
        if (widget_aux_.count(aux_id)) {
            pick = int(widget_aux_[aux_id]);
        } else {
            const float mx = (input_.mouse_pos().x - track.x) /
                             std::max(1.0f, track.width);
            pick = std::fabs(mx - lo) <= std::fabs(mx - hi) ? 0 : 1;
            widget_aux_[aux_id] = float(pick);
        }
    } else {
        widget_aux_.erase(aux_id);
    }
    bool changed = false;
    if (ix.held && pick >= 0) {
        const float t = std::min(1.0f, std::max(0.0f,
                    (input_.mouse_pos().x - track.x) / std::max(1.0f, track.width)));
        if (pick == 0) {
            lo = std::min(t, hi);
        } else {
            hi = std::max(t, lo);
        }
        const float nlo = v_min + lo * (v_max - v_min);
        const float nhi = v_min + hi * (v_max - v_min);
        changed = nlo != *v_lo || nhi != *v_hi;
        *v_lo = nlo;
        *v_hi = nhi;
    }
    draw_grab(lo, pick == 0 && ix.held);
    draw_grab(hi, pick == 1 && ix.held);

    if (e > b) {
        draw_.add_text(*font_, {rect.x, rect.y + (h - font_->line_height()) * 0.5f},
                       theme_.text, b, e);
    }
    char buf[80];
    char f2[32];
    std::snprintf(f2, sizeof(f2), "%%s - %%s");
    char slo[24], shi[24];
    std::snprintf(slo, sizeof(slo), fmt ? fmt : "%.1f", double(*v_lo));
    std::snprintf(shi, sizeof(shi), fmt ? fmt : "%.1f", double(*v_hi));
    std::snprintf(buf, sizeof(buf), "%s - %s", slo, shi);
    (void)f2;
    const Vec2 vs = text_size(buf);
    draw_.add_text(*font_, {rect.x + rect.width - vs.x, rect.y + (h - vs.y) * 0.5f},
                   theme_.text_dim, buf);
    advance_after_item(rect);
    return changed;
}

void Context::spinner(const char* str_id, float radius, float thickness) {
    const float r = radius > 0.0f ? radius : 10.0f;
    const float d = r * 2.0f + thickness * 2.0f;
    const Rect rect = row_rect(d);
    const Vec2 center{rect.x + r + thickness, rect.y + d * 0.5f};
    const float a0 = float(ui_time_) * 5.0f;
    if (theme_.glass > 0.01f) {
        draw_.add_arc(center, r, a0, a0 + 4.71f,
                      theme_.glow.with_alpha(theme_.glow.a * 0.9f), 24,
                      thickness + 3.0f);
    }
    draw_.add_arc(center, r, a0, a0 + 4.71f, theme_.accent, 24, thickness);
    draw_.add_arc(center, r, a0 + 3.14f, a0 + 6.8f,
                  Color{theme_.accent.r, theme_.accent.g, theme_.accent.b, 0.35f}, 24,
                  thickness);
    if (theme_.glass > 0.01f) {
        // Fading motion trail behind the head.
        for (int k = 1; k <= 3; ++k) {
            const float fade = 0.22f / float(k);
            draw_.add_arc(center, r, a0 - 0.35f * float(k) - 1.2f, a0 - 0.35f * float(k),
                          Color{theme_.accent.r, theme_.accent.g, theme_.accent.b, fade},
                          12, thickness * (1.0f - 0.12f * float(k)));
        }
    }
    (void)str_id;
    advance_after_item(rect);
}

void Context::label_separator(const char* text) {
    const float h = std::max(theme_.item_height, font_->line_height() + 8.0f);
    const Rect rect = row_rect(h);
    const float mid = rect.y + h * 0.5f;
    if (text && *text) {
        const Vec2 s = text_size(text);
        draw_.add_text(*font_, {rect.x, mid - s.y * 0.5f}, theme_.text_dim, text,
                       nullptr, 1.2f);
        const float line_x = rect.x + s.x + 14.0f;
        if (line_x < rect.x + rect.width) {
            draw_.add_line({line_x, mid}, {rect.x + rect.width, mid}, theme_.separator);
        }
    } else {
        draw_.add_line({rect.x, mid}, {rect.x + rect.width, mid}, theme_.separator);
    }
    advance_after_item(rect);
}

bool Context::button_variant(const char* label, int variant, Vec2 size) {
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const Vec2 ts = text_size(b, e);
    const float pad = theme_.window_padding_x * 0.9f;
    const float w = size.x > 0.0f ? size.x : ts.x + pad * 2.0f;
    const float h = size.y > 0.0f ? size.y : theme_.item_height;
    PanelFrame& panel = panel_stack_.back();
    const Rect rect{panel.cursor.x, panel.cursor.y, w, h};
    const Interaction ix = interact(item_id(label), rect);
    const bool pressed = ix.held || ix.clicked;

    Color top, bottom, border, txt;
    switch (variant) {
        case 1: // primary
            top = mix(theme_.accent_top, theme_.accent_active, pressed ? 1.0f : 0.0f);
            bottom = mix(theme_.accent, theme_.accent_active, pressed ? 1.0f : 0.0f);
            if (ix.hovered && !pressed) {
                top = mix(top, theme_.accent_hover, 0.5f);
                bottom = mix(bottom, theme_.accent_hover, 0.5f);
            }
            border = theme_.border_highlight;
            txt = theme_.check_mark;
            break;
        case 2: // danger
            top = theme_.danger_top;
            bottom = theme_.danger;
            if (ix.hovered) top = theme_.danger_hover;
            if (pressed) top = bottom = theme_.danger;
            border = theme_.border_highlight;
            txt = theme_.check_mark;
            break;
        case 3: // success
            top = mix(theme_.success, Color{1, 1, 1, 1}, 0.18f);
            bottom = theme_.success;
            if (pressed) top = bottom = theme_.success;
            border = theme_.border_highlight;
            txt = Color{0.05f, 0.1f, 0.06f, 1.0f};
            break;
        case 4: // outline
            top = bottom = ix.hovered ? theme_.frame_bg_hovered : Color{0, 0, 0, 0};
            border = theme_.accent;
            txt = theme_.accent;
            break;
        default:
            top = mix(theme_.button_top, theme_.button_active, pressed ? 1.0f : 0.0f);
            bottom = mix(theme_.button, theme_.button_active, pressed ? 1.0f : 0.0f);
            if (ix.hovered && !pressed) {
                top = mix(top, theme_.button_hovered, 0.6f);
                bottom = mix(bottom, theme_.button_hovered, 0.6f);
            }
            border = theme_.border_highlight;
            txt = theme_.button_text;
            break;
    }
    draw_.add_rect_filled_gradient(rect, top, bottom, theme_.frame_rounding);
    draw_.add_rect(rect, border, theme_.frame_rounding);
    draw_.add_text(*font_, {rect.x + (w - ts.x) * 0.5f, rect.y + (h - ts.y) * 0.5f}, txt,
                   b, e);
    advance_after_item(rect);
    return ix.clicked;
}

bool Context::begin_card(const char* title, Vec2 size) {
    PanelFrame& parent = panel_stack_.back();
    const float w = size.x > 0.0f ? size.x : content_width();
    const float h = size.y > 0.0f ? size.y : theme_.item_height * 4.0f;
    const Rect rect{parent.cursor.x, parent.cursor.y, w, h};
    const float r = theme_.card_rounding;

    // Layered shadow + gradient body + hairline (the card look).
    draw_.add_rect_filled(Rect{rect.x + 2.0f, rect.y + 4.0f, rect.width, rect.height},
                          theme_.shadow_color, r);
    const float G = theme_.glass;
    if (G > 0.01f && theme_.glass_blur > 0.01f) {
        draw_.add_glass_panel(rect, theme_.glass_tint, r,
                              theme_.glass_blur * G);
    }
    draw_.add_rect_filled_gradient(rect, theme_.card_bg_top, theme_.card_bg, r);
    if (G > 0.01f) {
        draw_.add_rect_filled_gradient(
            Rect{rect.x + 1.0f, rect.y + 1.0f, rect.width - 2.0f,
                 rect.height * 0.5f},
            Color{1.0f, 1.0f, 1.0f, 0.10f * theme_.gloss * G},
            Color{1.0f, 1.0f, 1.0f, 0.0f}, r - 1.0f);
    }
    draw_.add_rect(rect, theme_.card_border, r);
    if (G > 0.01f && theme_.glass_edge > 0.01f) {
        draw_.add_line({rect.x + r + 1.0f, rect.y + 2.0f},
                       {rect.x + rect.width - r - 1.0f, rect.y + 2.0f},
                       theme_.edge_light.with_alpha(
                           theme_.edge_light.a * theme_.glass_edge * G),
                       1.6f);
    }
    draw_.add_rect(Rect{rect.x + 1.0f, rect.y + 1.0f, rect.width - 2.0f,
                        rect.height - 2.0f},
                   Color{theme_.border_highlight.r, theme_.border_highlight.g,
                         theme_.border_highlight.b,
                         theme_.border_highlight.a * 0.6f},
                   r - 1.0f);

    float top = rect.y + theme_.window_padding_y;
    if (title && *title) {
        draw_.add_text(*font_, {rect.x + theme_.window_padding_x, top}, theme_.text_dim,
                       title, nullptr, 1.3f);
        top += font_->line_height() + 8.0f;
        draw_.add_line({rect.x + theme_.window_padding_x, top - 4.0f},
                       {rect.x + rect.width - theme_.window_padding_x, top - 4.0f},
                       theme_.separator);
    }

    PanelFrame pf{};
    pf.id = item_id(title && *title ? title : "#card");
    pf.rect = rect;
    pf.body = Rect{rect.x, top, rect.width, rect.y + rect.height - top};
    pf.cursor = {rect.x + theme_.window_padding_x, top + 2.0f};
    pf.content_min = pf.cursor;
    pf.content_max = pf.cursor;
    pf.line_x = pf.cursor.x;
    panel_stack_.push_back(pf);
    last_item_rect_ = rect;
    return true;
}

void Context::end_card() {
    if (panel_stack_.size() <= 1) {
        return;
    }
    const PanelFrame pf = panel_stack_.back();
    panel_stack_.pop_back();
    advance_after_item(pf.rect);
}

void Context::theme_set_color(const char* name, Color color) {
    if (!name) return;
    struct Entry { const char* n; Color Theme::* m; };
    static const Entry kEntries[] = {
        {"window_bg", &Theme::window_bg}, {"panel_bg", &Theme::panel_bg},
        {"title_bg", &Theme::title_bg}, {"title_bg_active", &Theme::title_bg_active},
        {"border", &Theme::border}, {"shadow", &Theme::shadow},
        {"text", &Theme::text}, {"text_dim", &Theme::text_dim},
        {"text_disabled", &Theme::text_disabled}, {"accent", &Theme::accent},
        {"accent_hover", &Theme::accent_hover}, {"accent_active", &Theme::accent_active},
        {"button", &Theme::button}, {"button_hovered", &Theme::button_hovered},
        {"button_active", &Theme::button_active}, {"button_text", &Theme::button_text},
        {"frame_bg", &Theme::frame_bg}, {"frame_bg_hovered", &Theme::frame_bg_hovered},
        {"frame_bg_active", &Theme::frame_bg_active}, {"check_mark", &Theme::check_mark},
        {"slider_track", &Theme::slider_track}, {"slider_fill", &Theme::slider_fill},
        {"slider_grab", &Theme::slider_grab},
        {"slider_grab_border", &Theme::slider_grab_border},
        {"input_bg", &Theme::input_bg}, {"input_border", &Theme::input_border},
        {"input_text", &Theme::input_text}, {"caret", &Theme::caret},
        {"separator", &Theme::separator}, {"progress_fill", &Theme::progress_fill},
        {"panel_bg_top", &Theme::panel_bg_top}, {"button_top", &Theme::button_top},
        {"accent_top", &Theme::accent_top}, {"title_accent", &Theme::title_accent},
        {"border_highlight", &Theme::border_highlight},
        {"card_bg", &Theme::card_bg}, {"card_bg_top", &Theme::card_bg_top},
        {"card_border", &Theme::card_border},
        {"toggle_track", &Theme::toggle_track},
        {"toggle_track_on", &Theme::toggle_track_on},
        {"toggle_knob", &Theme::toggle_knob},
        {"danger", &Theme::danger}, {"danger_top", &Theme::danger_top},
        {"danger_hover", &Theme::danger_hover}, {"success", &Theme::success},
        {"warning", &Theme::warning}, {"shadow_color", &Theme::shadow_color},
        {"glow", &Theme::glow},
    };
    for (const Entry& e : kEntries) {
        if (std::strcmp(name, e.n) == 0) {
            theme_.*(e.m) = color;
            return;
        }
    }
}

void Context::theme_set_float(const char* name, float value) {
    if (!name) return;
    struct Entry { const char* n; float Theme::* m; };
    static const Entry kEntries[] = {
        {"window_rounding", &Theme::window_rounding},
        {"window_padding_x", &Theme::window_padding_x},
        {"window_padding_y", &Theme::window_padding_y},
        {"title_bar_height", &Theme::title_bar_height},
        {"item_spacing_x", &Theme::item_spacing_x},
        {"item_spacing_y", &Theme::item_spacing_y},
        {"item_height", &Theme::item_height},
        {"frame_rounding", &Theme::frame_rounding},
        {"frame_border_size", &Theme::frame_border_size},
        {"separator_thickness", &Theme::separator_thickness},
        {"indent_spacing", &Theme::indent_spacing},
        {"grab_min_size", &Theme::grab_min_size},
        {"shadow_size", &Theme::shadow_size},
        {"card_rounding", &Theme::card_rounding},
        {"grab_rounding", &Theme::grab_rounding},
        {"toggle_width", &Theme::toggle_width},
        {"toggle_height", &Theme::toggle_height},
        {"glow_size", &Theme::glow_size},
        {"frame_gradient", &Theme::frame_gradient},
        {"animation_speed", &Theme::animation_speed},
        {"font_size", &Theme::font_size},
    };
    for (const Entry& e : kEntries) {
        if (std::strcmp(name, e.n) == 0) {
            theme_.*(e.m) = value;
            return;
        }
    }
}

// ── v5: menus, trees, tables ────────────────────────────────────────────────

void Context::indent(float width) {
    PanelFrame& panel = panel_stack_.back();
    const float w = width > 0.0f ? width : theme_.indent_spacing;
    panel.line_x += w;
    panel.cursor.x = panel.line_x;
}

void Context::unindent(float width) {
    PanelFrame& panel = panel_stack_.back();
    const float w = width > 0.0f ? width : theme_.indent_spacing;
    panel.line_x -= w;
    if (panel.line_x < panel.body.x + theme_.window_padding_x) {
        panel.line_x = panel.body.x + theme_.window_padding_x;
    }
    panel.cursor.x = panel.line_x;
}

bool Context::tree_node(const char* label, bool* open) {
    if (!open) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const float h = theme_.item_height;
    const Rect rect = row_rect(h);
    const uint32_t id = item_id(label);
    const Interaction ix = interact(id, rect);

    if (ix.clicked) {
        *open = !*open;
    }
    // Rotating arrow marker.
    const float cx = rect.x + 8.0f;
    const float cy = rect.y + h * 0.5f;
    const float rot = *open ? 1.5708f : 0.0f; // 90 degrees when open
    const float ax = std::cos(rot), ay = std::sin(rot);
    auto rot_pt = [&](float px, float py) {
        return Vec2{cx + px * ax - py * ay, cy + px * ay + py * ax};
    };
    const Vec2 p0 = rot_pt(-3.0f, -4.0f);
    const Vec2 p1 = rot_pt(4.0f, 0.0f);
    const Vec2 p2 = rot_pt(-3.0f, 4.0f);
    draw_.add_line(p0, p1, ix.hovered ? theme_.text : theme_.text_dim, 1.6f);
    draw_.add_line(p1, p2, ix.hovered ? theme_.text : theme_.text_dim, 1.6f);
    draw_.add_line(p2, p0, ix.hovered ? theme_.text : theme_.text_dim, 1.6f);

    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    draw_.add_text(*font_, {rect.x + 20.0f, rect.y + (h - font_->line_height()) * 0.5f},
                   *open ? theme_.text : theme_.text_dim, b, e);
    advance_after_item(rect);

    if (*open) {
        tree_stack_.push_back(panel.line_x);
        indent(theme_.indent_spacing);
    }
    return *open;
}

void Context::tree_pop() {
    if (tree_stack_.empty()) {
        return;
    }
    PanelFrame& panel = panel_stack_.back();
    panel.line_x = tree_stack_.back();
    tree_stack_.pop_back();
    panel.cursor.x = panel.line_x;
    panel.cursor.y += theme_.item_spacing_y * 0.5f;
}

bool Context::begin_menu_bar() {
    PanelFrame& panel = panel_stack_.back();
    const float h = theme_.item_height * 0.92f;
    const Rect rect{panel.body.x, panel.cursor.y, panel.body.width, h};
    draw_.add_rect_filled_gradient(rect, theme_.title_bg, theme_.panel_bg, 0.0f);
    draw_.add_line({rect.x, rect.y + rect.height - 0.5f},
                   {rect.x + rect.width, rect.y + rect.height - 0.5f}, theme_.separator);

    MenuBarFrame mb{};
    mb.bar_rect = rect;
    mb.x_cursor = rect.x + theme_.window_padding_x * 0.5f;
    mb.open_id = 0;
    menu_stack_.push_back(mb);
    return true;
}

void Context::end_menu_bar() {
    if (menu_stack_.empty()) {
        return;
    }
    const MenuBarFrame mb = menu_stack_.back();
    menu_stack_.pop_back();
    // Click outside the bar and its popup closes the open menu.
    if (menu_open_id_ && input_.mouse_clicked(PRISM_MOUSE_BUTTON_LEFT)) {
        const Vec2 m = input_.mouse_pos();
        if (!mb.bar_rect.contains(m) && !menu_popup_rect_.contains(m)) {
            menu_open_id_ = 0;
            menu_popup_rect_ = Rect{}; // menu closed: drop the popup hit region
        }
    }
    PanelFrame& panel = panel_stack_.back();
    panel.cursor = {panel.line_x, mb.bar_rect.y + mb.bar_rect.height +
                                      theme_.item_spacing_y};
}

bool Context::begin_menu(const char* label) {
    if (menu_stack_.empty()) {
        return false;
    }
    MenuBarFrame& mb = menu_stack_.back();
    const char *b, *e;
    std::string storage;
    split_id(label, &b, &e, storage);
    const Vec2 ts = text_size(b, e);
    const float w = ts.x + theme_.window_padding_x * 1.4f;
    const Rect rect{mb.x_cursor, mb.bar_rect.y + 2.0f, w, mb.bar_rect.height - 4.0f};
    mb.x_cursor += w + 2.0f;

    const uint32_t id = item_id(label);
    const bool is_open = menu_open_id_ == id;
    const Interaction ix = interact(id, rect);
    last_item_rect_ = rect;
    if (ix.clicked) {
        menu_open_id_ = is_open ? 0 : id;
        if (!menu_open_id_) {
            menu_popup_rect_ = Rect{};
        }
    }
    const bool open_now = menu_open_id_ == id;
    if (ix.hovered || open_now) {
        draw_.add_rect_filled(rect, open_now ? theme_.frame_bg_active
                                             : theme_.frame_bg_hovered,
                              theme_.frame_rounding * 0.5f);
    }
    draw_.add_text(*font_, {rect.x + theme_.window_padding_x * 0.7f,
                            rect.y + (rect.height - font_->line_height()) * 0.5f},
                   open_now ? theme_.text : theme_.text_dim, b, e);

    if (!open_now) {
        return false;
    }
    // Dropdown context: items draw into this popup until end_menu.
    MenuBarFrame popup = mb;
    popup.in_popup = true;
    popup.popup_pos = {rect.x, mb.bar_rect.y + mb.bar_rect.height};
    popup.popup_w = std::max(w, 180.0f);
    menu_stack_.push_back(popup);
    // Surface + items are deferred to end_frame (popups draw topmost).
    menu_bg_draw_ = Rect{popup.popup_pos.x, popup.popup_pos.y, popup.popup_w,
                         menu_popup_h_};
    menu_bg_valid_ = true;
    menu_draws_.clear();
    return true;
}

bool Context::menu_item(const char* label, const char* shortcut, bool selected) {
    if (menu_stack_.empty() || !menu_stack_.back().in_popup) {
        return false;
    }
    MenuBarFrame& mb = menu_stack_.back();
    const float h = theme_.item_height * 0.92f;
    // Item rows stack below the popup origin; track via widget_aux_ on the
    // popup origin hash (stable within one menu).
    const uint32_t stack_id = item_id("##menustack");
    float y = widget_aux_.count(stack_id) ? widget_aux_[stack_id]
                                          : mb.popup_pos.y + 4.0f;
    const Rect rect{mb.popup_pos.x + 2.0f, y, mb.popup_w - 4.0f, h};
    widget_aux_[stack_id] = y + h;

    const Interaction ix = interact(item_id(label), rect);
    last_item_rect_ = rect;
    MenuItemDraw item;
    item.rect = rect;
    item.label = label;
    item.shortcut = shortcut ? shortcut : "";
    item.hovered = ix.hovered;
    item.selected = selected;
    menu_draws_.push_back(std::move(item));
    if (ix.clicked) {
        menu_open_id_ = 0;           // menus close on activation
        menu_popup_rect_ = Rect{};
    }
    return ix.clicked;
}

void Context::end_menu() {
    if (menu_stack_.empty()) {
        return;
    }
    MenuBarFrame popup = menu_stack_.back();
    menu_stack_.pop_back();
    (void)popup;
    if (popup.in_popup) {
        const uint32_t stack_id = item_id("##menustack");
        float bottom = widget_aux_.count(stack_id) ? widget_aux_[stack_id]
                                                   : popup.popup_pos.y + 28.0f;
        widget_aux_.erase(stack_id);
        // Finish the dropdown: border + shadow over the reserved area.
        const Rect pr{popup.popup_pos.x, popup.popup_pos.y, popup.popup_w,
                      bottom - popup.popup_pos.y + 4.0f};
        menu_popup_rect_ = pr;
        menu_popup_h_ = pr.height;   // remembered for background sizing
        menu_bg_draw_ = pr;          // exact bounds for the deferred pass
        menu_bg_valid_ = true;
    }
}

bool Context::begin_table(const char* str_id, const char* const* headers,
                          int column_count) {
    if (!headers || column_count <= 0) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    TableFrame tf{};
    tf.id = item_id(str_id);
    tf.columns = column_count;
    const float avail = std::max(0.0f, panel.body.x + panel.body.width -
                                           theme_.window_padding_x - panel.cursor.x);
    tf.col_w = avail / float(column_count);
    tf.rect = {panel.cursor.x, panel.cursor.y, avail, 0.0f};
    tf.header_h = theme_.item_height * 0.86f;
    tf.row_y = tf.rect.y;
    tf.col = 0;
    tf.row = -1;

    // Header row.
    draw_.add_rect_filled(
        Rect{tf.rect.x, tf.rect.y, tf.rect.width, tf.header_h}, theme_.frame_bg,
        4.0f);
    for (int c = 0; c < column_count; ++c) {
        const float x = tf.rect.x + float(c) * tf.col_w;
        draw_.add_text(*font_, {x + 10.0f,
                                tf.rect.y + (tf.header_h - font_->line_height()) * 0.5f},
                       theme_.text_dim, headers[c], nullptr, 1.1f);
    }
    tf.row_y = tf.rect.y + tf.header_h;
    table_stack_.push_back(tf);
    return true;
}

bool Context::table_next_row() {
    if (table_stack_.empty()) {
        return false;
    }
    TableFrame& tf = table_stack_.back();
    if (tf.row >= 0) {
        // Hairline under the finished row.
        draw_.add_line({tf.rect.x, tf.row_y - 0.5f},
                       {tf.rect.x + tf.rect.width, tf.row_y - 0.5f},
                       theme_.separator);
    }
    ++tf.row;
    tf.col = 0;
    // Row hover highlight.
    const float h = theme_.item_height;
    const Rect row_rect{tf.rect.x, tf.row_y, tf.rect.width, h};
    if (row_rect.contains(input_.mouse_pos())) {
        draw_.add_rect_filled(row_rect, Color{theme_.accent.r, theme_.accent.g,
                                              theme_.accent.b, 0.07f},
                              3.0f);
    }
    table_stack_.back().row_y += h;
    return true;
}

bool Context::table_next_column() {
    if (table_stack_.empty()) {
        return false;
    }
    TableFrame& tf = table_stack_.back();
    if (tf.col >= tf.columns) {
        return false;
    }
    PanelFrame& panel = panel_stack_.back();
    const float x = tf.rect.x + float(tf.col) * tf.col_w + 10.0f;
    const float y = tf.row_y - theme_.item_height + (theme_.item_height - font_->line_height()) * 0.5f;
    panel.cursor = {x, y};
    panel.line_x = x;
    ++tf.col;
    return true;
}

void Context::end_table() {
    if (table_stack_.empty()) {
        return;
    }
    const TableFrame tf = table_stack_.back();
    table_stack_.pop_back();
    const float total_h = tf.row_y - tf.rect.y;
    // Outer border + column separators.
    draw_.add_rect(Rect{tf.rect.x, tf.rect.y, tf.rect.width, total_h},
                   theme_.card_border, 6.0f);
    for (int c = 1; c < tf.columns; ++c) {
        const float x = tf.rect.x + float(c) * tf.col_w;
        draw_.add_line({x, tf.rect.y + tf.header_h}, {x, tf.rect.y + total_h},
                       theme_.separator);
    }
    draw_.add_line({tf.rect.x, tf.rect.y + tf.header_h - 0.5f},
                   {tf.rect.x + tf.rect.width, tf.rect.y + tf.header_h - 0.5f},
                   theme_.card_border);
    advance_after_item(Rect{tf.rect.x, tf.rect.y, tf.rect.width, total_h});
}

void Context::set_post_effect(const char* name, float strength) {
    int id = 0;
    if (name) {
        if (std::strcmp(name, "scanlines") == 0) id = 1;
        else if (std::strcmp(name, "vignette") == 0) id = 2;
        else if (std::strcmp(name, "noise") == 0) id = 3;
        else if (std::strcmp(name, "crt") == 0) id = 4;
    }
    post_effect_id_ = id;
    post_effect_strength_ = std::min(1.0f, std::max(0.0f, strength));
}

void Context::set_custom_effect_glsl(const char* source) {
    custom_shader_ = source ? source : "";
}

void Context::set_custom_effect_spirv(const void* words, size_t word_bytes) {
    custom_spirv_ = words;
    custom_spirv_size_ = word_bytes;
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

namespace {
// Screen-space post effect for the software backend — keep the math in
// sync with prism_effect() in the GPU fragment shaders.
inline float sw_smoothstep(float e0, float e1, float x) {
    const float t = std::min(1.0f, std::max(0.0f, (x - e0) / (e1 - e0)));
    return t * t * (3.0f - 2.0f * t);
}
void apply_post_effect_sw(uint8_t* px, float fx, float fy, float w, float h, int id,
                          float strength, float time) {
    float r = px[0] / 255.0f, g = px[1] / 255.0f, b = px[2] / 255.0f;
    const float kPi = 3.14159265f;
    if (id == 1 || id == 4) { // scanlines
        const float s = 0.88f + 0.12f * std::sin(fy * kPi);
        const float m = 1.0f + (s - 1.0f) * strength;
        r *= m; g *= m; b *= m;
    }
    if (id == 2 || id == 4) { // vignette
        const float dx = fx / w - 0.5f;
        const float dy = fy / h - 0.5f;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float f = sw_smoothstep(0.9f, 0.35f, d);
        const float m = 1.0f + (f - 1.0f) * strength;
        r *= m; g *= m; b *= m;
    }
    if (id == 3 || id == 4) { // noise
        const float dotv = (fx + time * 61.0f) * 12.9898f + (fy + time * 61.0f) * 78.233f;
        const float n = std::fmod(std::sin(dotv) * 43758.5453f, 1.0f);
        const float nn = n < 0.0f ? n + 1.0f : n;
        const float amt = (nn - 0.5f) * 0.22f * strength;
        r += amt; g += amt; b += amt;
    }
    px[0] = uint8_t(std::min(255.0f, std::max(0.0f, r * 255.0f)));
    px[1] = uint8_t(std::min(255.0f, std::max(0.0f, g * 255.0f)));
    px[2] = uint8_t(std::min(255.0f, std::max(0.0f, b * 255.0f)));
}
} // namespace

void Context::render_software(uint8_t* rgba, int width, int height, int stride) const {
    sw::RenderTarget target{rgba, width, height, stride};
    // Logical draw-list units -> device pixels of the target buffer.
    const float scale = frame_.display_width > 0.0f
                            ? float(width) / frame_.display_width
                            : raster_scale_;
    sw::render(draw_, font_->atlas_pixels(), font_->atlas_width(), font_->atlas_height(),
               target, theme_.window_bg, scale);
    if (draw_.post_effect_id > 0 && draw_.post_effect_strength > 0.0f) {
        const float time = float(ui_time_);
        for (int y = 0; y < height; ++y) {
            uint8_t* row = rgba + size_t(y) * size_t(stride);
            for (int x = 0; x < width; ++x) {
                apply_post_effect_sw(row + size_t(x) * 4, float(x), float(y),
                                     float(width), float(height), draw_.post_effect_id,
                                     draw_.post_effect_strength, time);
            }
        }
    }
}

} // namespace prism::im
