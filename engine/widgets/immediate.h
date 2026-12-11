// engine/widgets/immediate.h — immediate-mode UI context (Dear ImGui model).
//
// Frame loop (per PRISMGUI ABI docs):
//   ctx.begin_frame(params);
//   ctx.push_event(...)   // input for this frame
//   ctx.begin_panel("Window"); ... widgets ...; ctx.end_panel();
//   ctx.end_frame();
//   -> ctx.draw_list() for rendering.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "engine/core/types.h"
#include "engine/events/input.h"
#include "engine/rendering/draw_list.h"
#include "engine/rendering/font.h"
#include "engine/styling/theme.h"
#include "engine/widgets/painter.h"
#include "include/prismgui/prismgui.h"

namespace prism::im {

struct FrameParams {
    float display_width = 0.0f;
    float display_height = 0.0f;
    float dpi_scale = 1.0f;
    double time_seconds = 0.0;
};

class Context {
public:
    Context();
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;

    // `font_path` empty => built-in default font.  `raster_scale` packs the
    // font atlas at N x logical size for DPI/supersampled rendering.
    // Returns false on font failure (the context falls back to the built-in
    // font).
    bool initialize(const char* font_path, float font_size, const char* theme_name,
                    float raster_scale = 1.0f);

    void set_theme(const char* theme_name);
    const Theme& theme() const { return theme_; }
    const r::Font& font() const { return *font_; }
    // Logical display size of the current frame (GPU backends compute their
    // logical->pixel scale from it).
    float display_width() const { return frame_.display_width; }
    float display_height() const { return frame_.display_height; }

    void begin_frame(const FrameParams& params);
    void end_frame();
    void push_event(const prism_event& event);

    // --- panels (titled, movable windows) ---
    void set_next_window_pos(Vec2 pos);
    void set_next_window_size(Vec2 size);
    bool begin_panel(const char* title);
    void end_panel();

    // --- widgets ---
    void text(const char* text);
    void text_colored(Color color, const char* text);
    bool button(const char* label);
    bool button_sized(const char* label, Vec2 size);
    bool checkbox(const char* label, bool* value);
    bool slider_float(const char* label, float* value, float v_min, float v_max,
                      const char* fmt);
    bool input_text(const char* label, char* buf, size_t buf_size);
    void progress_bar(float fraction, float width, const char* overlay_text);
    void separator();
    void same_line(float spacing = -1.0f);
    void spacing();

    // --- item queries (valid after a widget call) ---
    Rect last_item_rect() const { return last_item_rect_; }
    bool last_item_hovered() const { return last_item_hovered_; }
    bool last_item_active() const { return last_item_active_; }

    // --- output ---
    const r::DrawList& draw_list() const { return draw_; }
    const InputState& input() const { return input_; }
    void render_software(uint8_t* rgba, int width, int height, int stride) const;

private:
    struct PanelPersist {
        Vec2 pos{60.0f, 60.0f};
        Vec2 size{0.0f, 0.0f};      // explicit size; (0,0) = auto
        Vec2 auto_size{380.0f, 260.0f};
        Vec2 drag_offset{};
    };
    struct PanelFrame {
        uint32_t id = 0;
        Rect rect{};
        Rect body{};
        Vec2 cursor{};
        Vec2 content_min{};
        Vec2 content_max{};
        Rect last_item{};
        bool is_root = false;
    };
    struct TextEditState {
        size_t caret = 0;
    };

    uint32_t item_id(const char* label) const;
    struct Interaction {
        bool hovered = false;
        bool held = false;
        bool clicked = false;
    };
    Interaction interact(uint32_t id, const Rect& rect);

    // Per-widget animation state: eases toward 0/1 across frames.
    float anim_toward(uint32_t id, bool target, float speed_scale = 1.0f);
    std::unordered_map<uint32_t, float> anim_;
    double last_time_ = -1.0;
    float dt_ = 1.0f / 60.0f;

    float content_width() const;
    Rect row_rect(float height) const;          // full content width at cursor
    void advance_after_item(const Rect& rect);
    bool panel_obscured(uint32_t id, Vec2 mouse) const;
    void bump_z_order(uint32_t id);
    Vec2 text_size(const char* text, const char* text_end = nullptr) const;

    Theme theme_;
    std::unique_ptr<r::Font> font_;
    float raster_scale_ = 1.0f;
    r::DrawList draw_;
    InputState input_;

    FrameParams frame_{};
    bool in_frame_ = false;

    std::vector<PanelFrame> panel_stack_;
    std::unordered_map<uint32_t, PanelPersist> panels_;
    std::vector<uint32_t> z_order_; // back() = topmost
    uint32_t dragging_panel_ = 0;

    uint32_t active_id_ = 0;
    uint32_t focus_id_ = 0;
    uint32_t hovered_panel_id_ = 0;
    Rect last_item_rect_{};
    bool last_item_hovered_ = false;
    bool last_item_active_ = false;

    bool has_next_pos_ = false;
    bool has_next_size_ = false;
    Vec2 next_pos_{};
    Vec2 next_size_{};

    std::unordered_map<uint32_t, TextEditState> text_states_;
};

} // namespace prism::im
