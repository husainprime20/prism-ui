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
    // Hit target with no visuals (custom rows, nav items, card clicks).
    bool invisible_button(const char* str_id, Vec2 size);
    bool checkbox(const char* label, bool* value);
    bool slider_float(const char* label, float* value, float v_min, float v_max,
                      const char* fmt);
    // Explicit-width slider (app chrome, sidebars).  width 0 = full row.
    bool slider_float_sized(const char* label, float* value, float v_min, float v_max,
                            float width, const char* fmt);
    bool input_text(const char* label, char* buf, size_t buf_size);
    void progress_bar(float fraction, float width, const char* overlay_text);
    void separator();
    void same_line(float spacing = -1.0f);
    void spacing();

    // --- v3: structure ---
    // Scrollable region.  Widgets submitted between begin/end scroll inside
    // `height` pixels with smooth animated scrolling + scrollbar.
    bool begin_scroll(const char* str_id, float height);
    void end_scroll();
    // Collapsing section.  Returns true when the content is visible; pass a
    // persistent `open` flag to keep state across frames.
    bool collapsing(const char* label, bool* open);
    bool begin_tabs(const char* str_id);
    bool tab(const char* label, bool* selected);
    void end_tabs();
    bool radio(const char* label, bool* active);
    bool combo(const char* label, const char* const* items, int count, int* current);

    // --- v3: feedback & overlays ---
    void tooltip(const char* text);            // explicit tooltip at the cursor
    void set_item_tooltip(const char* text);   // tooltip for the previous item
    void toast(int kind, const char* message); // 0 info, 1 ok, 2 warn, 3 error
    bool begin_modal(const char* title);       // centered overlay dialog
    void end_modal();

    // --- v3: data visualization ---
    void sparkline(const float* values, int count, float width = 0.0f,
                   float height = 28.0f);
    void ring_gauge(float fraction, float size = 64.0f, const char* caption = nullptr,
                    const char* value_text = nullptr);
    void metric(const char* label, const char* value, const char* unit,
                float width = 0.0f);

    // --- v4 widgets: modern controls ---
    bool toggle(const char* label, bool* value); // pill switch, label left
    bool segmented(const char* str_id, const char* const* items, int count,
                   int* current); // segmented control
    bool drag_float(const char* label, float* value, float speed, float v_min,
                    float v_max, const char* fmt = nullptr); // drag scalar
    bool slider_int(const char* label, int* value, int v_min, int v_max);
    bool slider_vertical(const char* str_id, float* value, float v_min, float v_max,
                         float width, float height, const char* fmt = nullptr);
    bool slider_range(const char* label, float* v_lo, float* v_hi, float v_min,
                      float v_max, const char* fmt = nullptr); // double grab
    void spinner(const char* str_id, float radius = 10.0f, float thickness = 3.0f);
    void label_separator(const char* text); // tracked caps + trailing rule
    bool button_variant(const char* label, int variant, Vec2 size = {});
    // 0 normal, 1 primary (accent gradient), 2 danger, 3 success, 4 outline
    bool begin_card(const char* title, Vec2 size); // title "" = bare card
    void end_card();

    // --- v5: menus, trees, tables ---
    void indent(float width = 0.0f);
    void unindent(float width = 0.0f);
    // Tree node: returns true while open (draw children, then tree_pop).
    bool tree_node(const char* label, bool* open);
    void tree_pop();
    // Menu bar (place at the top of a panel/root).  begin_menu returns true
    // while its dropdown is open; draw menu_items between begin/end_menu.
    bool begin_menu_bar();
    void end_menu_bar();
    bool begin_menu(const char* label);
    bool menu_item(const char* label, const char* shortcut = nullptr,
                   bool selected = false);
    void end_menu();
    // Table: equal-width columns with a header row and hairline grid.
    bool begin_table(const char* str_id, const char* const* headers, int column_count);
    bool table_next_row();
    bool table_next_column();
    void end_table();
    // Runtime theming — mutates this context's active Theme copy.
    void theme_set_color(const char* name, Color color);
    void theme_set_float(const char* name, float value);

    // --- post effects (screen-space shader pass) ---
    // "none" | "scanlines" | "vignette" | "noise" | "crt".  strength 0..1.
    void set_post_effect(const char* name, float strength = 1.0f);
    // Custom effect hook (advanced): `source` must define
    //   vec4 prism_effect(vec4 color, vec2 screen_pos);
    // GL compiles it at pipeline setup; Vulkan/DX11 need their own hooks
    // (set_custom_effect_spirv).  Pass nullptr to clear.  The string is
    // copied; it must be valid ASCII GLSL.
    void set_custom_effect_glsl(const char* source);
    void set_custom_effect_spirv(const void* words, size_t word_bytes);

    // --- v3: typography ---
    void heading(const char* text);
    void micro(const char* text); // tracked small caps
    void text_wrapped(const char* text, float wrap_width = 0.0f);

    // --- v3: layout & canvas ---
    // Absolute cursor placement inside the current panel body (app chrome,
    // fixed sidebars, custom grids).  `dummy` advances past reserved space.
    void set_cursor(Vec2 pos);
    Vec2 get_cursor() const;
    void dummy(Vec2 size);
    // Raw drawing at absolute display coordinates (custom app surfaces).
    void canvas_rect_filled(const Rect& rect, Color color, float rounding = 0.0f);
    void canvas_rect_gradient(const Rect& rect, Color top, Color bottom,
                              float rounding = 0.0f);
    void canvas_rect(const Rect& rect, Color color, float rounding = 0.0f,
                     float thickness = 1.0f);
    void canvas_line(Vec2 a, Vec2 b, Color color, float thickness = 1.0f);
    void canvas_text(Vec2 pos, const char* text, Color color, float scale = 1.0f);
    void canvas_circle_filled(Vec2 center, float radius, Color color);
    void canvas_circle(Vec2 center, float radius, Color color, float thickness = 1.0f);
    // Arc: radians, 0 = 12 o'clock, positive = clockwise.
    void canvas_arc(Vec2 center, float radius, float angle_min, float angle_max,
                    Color color, float thickness = 2.0f);
    // Scaled flowing text (display numerals) at the cursor.
    void text_scaled(const char* text, float scale);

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
        float line_x = 0.0f; // x where the current line began (set_cursor aware)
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
    double ui_time_ = 0.0; // monotonic UI clock (sums dt_)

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

    // --- v3 state ---
    struct ScrollState {
        float offset = 0.0f;
        float target = 0.0f;
        float view_h = 0.0f;
        float content_h = 0.0f;
        bool hovering = false;
    };
    struct ScrollFrame {
        uint32_t id = 0;
        Vec2 saved_cursor{};
        float saved_line_x = 0.0f;
        Rect view{};
    };
    struct TabState {
        float indicator_x = 0.0f;
        float indicator_w = 0.0f;
        int selected_index = -1; // exclusivity enforcement across the bar
    };
    struct ComboState {
        bool open = false;
    };
    struct ToastItem {
        int kind = 0;
        std::string message;
        double start = 0.0;
    };
    struct TabFrame {
        uint32_t id = 0;
        float start_x = 0.0f;
        float start_y = 0.0f;
        float target_x = 0.0f;
        float target_w = 0.0f;
        float row_w = 0.0f;
        int next_index = 0;
    };
    std::unordered_map<uint32_t, ScrollState> scrolls_;
    std::vector<ScrollFrame> scroll_stack_;
    std::unordered_map<uint32_t, TabState> tabs_;
    std::vector<TabFrame> tab_stack_;
    // v4: drag-slider last positions, range-grab selection, card frames.
    std::unordered_map<uint32_t, float> widget_aux_;
    // post-effect state (flushed into draw_ at end_frame)
    int post_effect_id_ = 0;
    float post_effect_strength_ = 1.0f;
    std::string custom_shader_;
    const void* custom_spirv_ = nullptr;
    size_t custom_spirv_size_ = 0;
    // v5: menu bar / tree / table state.
    struct MenuBarFrame {
        Rect bar_rect{};
        float x_cursor = 0.0f;
        uint32_t open_id = 0;
        bool in_popup = false;
        Vec2 popup_pos{};
        float popup_w = 0.0f;
    };
    struct TableFrame {
        uint32_t id = 0;
        Rect rect{};
        float col_w = 0.0f;
        int columns = 0;
        int col = 0;
        int row = -1;
        float row_y = 0.0f;
        float header_h = 0.0f;
    };
    std::vector<MenuBarFrame> menu_stack_;
    std::vector<int> tree_stack_; // saved line_x per open node
    std::vector<TableFrame> table_stack_;
    uint32_t menu_open_id_ = 0; // open dropdown (persists across frames)
    Rect menu_popup_rect_{};    // bounds of the open dropdown
    float menu_popup_h_ = 120.0f; // last dropdown height (background sizing)
    // Dropdown drawing is deferred to end_frame so popups render above all
    // application content (menus are topmost).
    struct MenuItemDraw {
        Rect rect{};
        std::string label, shortcut;
        bool hovered = false;
        bool selected = false;
    };
    std::vector<MenuItemDraw> menu_draws_;
    Rect menu_bg_draw_{};
    bool menu_bg_valid_ = false;
    std::unordered_map<uint32_t, ComboState> combos_;
    std::unordered_map<uint32_t, float> modal_heights_;
    std::vector<ToastItem> toasts_;
    uint32_t modal_id_ = 0;
    // Tooltips: hover tracking for the previous item.
    uint32_t tooltip_item_id_ = 0;
    double tooltip_hover_start_ = -1.0;
    std::string tooltip_text_;
    Vec2 tooltip_pos_{};
    // Overlay channel: toasts / tooltips / popups draw on top of everything.
    r::DrawList overlay_;
    void draw_toasts();
    void draw_menu_popups();
    void draw_tooltip();
    uint32_t overlay_id_ = 1; // id space for overlay-only widgets
};

} // namespace prism::im
