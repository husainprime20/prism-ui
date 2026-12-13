// engine/api/c_api.cpp — implementation of the stable C ABI (prismgui.h).
//
// Every exported symbol in the public header is defined here.  Internals
// (immediate context, retained tree, platform windows) are C++ classes
// hidden behind opaque handles; this file also owns ABI-level conversions
// between internal buffers and prism_draw_data.
#include "include/prismgui/prismgui.h"

#include <cstring>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include "engine/core/log.h"
#include "engine/platform/platform.h"
#include "engine/rendering/gpu_backend.h"
#include "engine/rendering/png.h"
#include "engine/widgets/immediate.h"
#include "engine/widgets/retained.h"

// ---------------------------------------------------------------- types ----

struct prism_context {
    std::unique_ptr<prism::im::Context> impl;
    // Converted draw-data mirror, valid until the next prism_begin_frame().
    std::vector<prism_vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<prism_draw_cmd> commands;
    prism_draw_data draw_data{};
};

struct prism_platform_window {
    std::unique_ptr<prism::plat::PlatformWindow> impl;
};

struct prism_widget {
    std::unique_ptr<prism::rt::Widget> owned; // before attach
    prism::rt::Widget* raw = nullptr;
    prism_widget_callback callback = nullptr;
    void* user_data = nullptr;
    bool attached = false;
};

struct prism_layout {
    std::unique_ptr<prism::rt::Layout> impl;
    std::vector<prism_widget*> children;
    bool attached = false;
};

struct prism_window {
    std::unique_ptr<prism::rt::Window> impl;
    std::vector<prism_widget*> widget_handles;
    std::vector<prism_layout*> layout_handles;
};

namespace {

void mirror_draw_data(prism_context* ctx) {
    const prism::r::DrawList& list = ctx->impl->draw_list();
    ctx->vertices.resize(list.vertices.size());
    for (size_t i = 0; i < list.vertices.size(); ++i) {
        const prism::r::Vertex& v = list.vertices[i];
        ctx->vertices[i] = prism_vertex{v.x, v.y, v.u, v.v, v.rgba};
    }
    ctx->indices = list.indices;
    ctx->commands.resize(list.commands.size());
    for (size_t i = 0; i < list.commands.size(); ++i) {
        const prism::r::DrawCmd& c = list.commands[i];
        ctx->commands[i] = prism_draw_cmd{
            prism_rect{c.clip_rect.x, c.clip_rect.y, c.clip_rect.width, c.clip_rect.height},
            c.index_offset, c.index_count, c.texture_id};
    }
    ctx->draw_data = prism_draw_data{};
    ctx->draw_data.vertices = ctx->vertices.data();
    ctx->draw_data.vertex_count = uint32_t(ctx->vertices.size());
    ctx->draw_data.indices = ctx->indices.data();
    ctx->draw_data.index_count = uint32_t(ctx->indices.size());
    ctx->draw_data.commands = ctx->commands.data();
    ctx->draw_data.command_count = uint32_t(ctx->commands.size());
    ctx->draw_data.display_width = list.clip_rect().width;
    ctx->draw_data.display_height = list.clip_rect().height;
}

void mirror_window_draw_data(prism_window* window, prism_draw_data* out) {
    static thread_local std::vector<prism_vertex> vertices;
    static thread_local std::vector<uint16_t> indices;
    static thread_local std::vector<prism_draw_cmd> commands;
    const prism::r::DrawList& list = window->impl->draw_list();
    vertices.resize(list.vertices.size());
    for (size_t i = 0; i < list.vertices.size(); ++i) {
        const prism::r::Vertex& v = list.vertices[i];
        vertices[i] = prism_vertex{v.x, v.y, v.u, v.v, v.rgba};
    }
    indices = list.indices;
    commands.resize(list.commands.size());
    for (size_t i = 0; i < list.commands.size(); ++i) {
        const prism::r::DrawCmd& c = list.commands[i];
        commands[i] = prism_draw_cmd{
            prism_rect{c.clip_rect.x, c.clip_rect.y, c.clip_rect.width, c.clip_rect.height},
            c.index_offset, c.index_count, c.texture_id};
    }
    *out = prism_draw_data{};
    out->vertices = vertices.data();
    out->vertex_count = uint32_t(vertices.size());
    out->indices = indices.data();
    out->index_count = uint32_t(indices.size());
    out->commands = commands.data();
    out->command_count = uint32_t(commands.size());
    out->display_width = window->impl->size().x;
    out->display_height = window->impl->size().y;
}

bool valid_size(uint32_t struct_size, size_t expected) {
    return struct_size == 0 || struct_size == uint32_t(expected);
}

} // namespace

extern "C" {

// ------------------------------------------------------------ versioning ----

uint32_t prism_abi_version(void) { return PRISM_ABI_VERSION; }

const char* prism_version_string(void)  try {
    return "0.1.0";
} catch (...) { return nullptr; }

const char* prism_status_string(prism_status status)  try {
    switch (status) {
    case PRISM_OK: return "PRISM_OK";
    case PRISM_ERR_INVALID_ARGUMENT: return "PRISM_ERR_INVALID_ARGUMENT";
    case PRISM_ERR_OUT_OF_MEMORY: return "PRISM_ERR_OUT_OF_MEMORY";
    case PRISM_ERR_UNSUPPORTED: return "PRISM_ERR_UNSUPPORTED";
    case PRISM_ERR_IO: return "PRISM_ERR_IO";
    case PRISM_ERR_FONT: return "PRISM_ERR_FONT";
    case PRISM_ERR_PLATFORM: return "PRISM_ERR_PLATFORM";
    case PRISM_ERR_ABI_MISMATCH: return "PRISM_ERR_ABI_MISMATCH";
    case PRISM_ERR_STATE: return "PRISM_ERR_STATE";
    case PRISM_ERR_NOT_FOUND: return "PRISM_ERR_NOT_FOUND";
    }
    return "PRISM_ERR_UNKNOWN";
} catch (...) { return nullptr; }

// ---------------------------------------------------------------- colors ----

prism_color prism_color_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a)  try {
    return prism_color{r / 255.0f, g / 255.0f, b / 255.0f, a / 255.0f};
} catch (...) { return {}; }

uint32_t prism_color_to_rgba8(prism_color c)  try {
    return prism::Color{c.r, c.g, c.b, c.a}.to_u32();
} catch (...) { return 0; }

// -------------------------------------------------------------- context ----

prism_status prism_create(const prism_config* cfg, prism_context** out_ctx)  try {
    if (!out_ctx) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    *out_ctx = nullptr;
    if (cfg && !valid_size(cfg->struct_size, sizeof(prism_config))) {
        return PRISM_ERR_ABI_MISMATCH;
    }
    auto* ctx = new (std::nothrow) prism_context();
    if (!ctx) {
        return PRISM_ERR_OUT_OF_MEMORY;
    }
    ctx->impl = std::make_unique<prism::im::Context>();
    const char* font_path = cfg ? cfg->font_path : nullptr;
    const float font_size = cfg ? cfg->font_size : 0.0f;
    const char* theme_name = (cfg && cfg->theme_name) ? cfg->theme_name : "dark";
    const float dpi_scale = (cfg && cfg->dpi_scale > 0.0f) ? cfg->dpi_scale : 1.0f;
    if (!ctx->impl->initialize(font_path, font_size, theme_name, dpi_scale)) {
        delete ctx;
        return PRISM_ERR_FONT;
    }
    *out_ctx = ctx;
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_destroy(prism_context* ctx)  try {
    delete ctx;
} catch (...) { return; }

void prism_begin_frame(prism_context* ctx, const prism_frame_params* params)  try {
    if (!ctx) {
        return;
    }
    prism::im::FrameParams fp;
    if (params && valid_size(params->struct_size, sizeof(prism_frame_params))) {
        fp.display_width = params->display_width;
        fp.display_height = params->display_height;
        fp.dpi_scale = params->dpi_scale > 0.0f ? params->dpi_scale : 1.0f;
        fp.time_seconds = params->time_seconds;
    }
    ctx->impl->begin_frame(fp);
} catch (...) { return; }

void prism_end_frame(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->end_frame();
    }
} catch (...) { return; }

void prism_push_event(prism_context* ctx, const prism_event* event)  try {
    if (ctx && event) {
        ctx->impl->push_event(*event);
    }
} catch (...) { return; }

prism_status prism_set_theme(prism_context* ctx, const char* theme_name)  try {
    if (!ctx || !theme_name) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    ctx->impl->set_theme(theme_name);
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_vec2 prism_get_mouse_pos(const prism_context* ctx) {
    if (!ctx) {
        return prism_vec2{0.0f, 0.0f};
    }
    const prism::Vec2 p = ctx->impl->input().mouse_pos();
    return prism_vec2{p.x, p.y};
}

int32_t prism_is_mouse_down(const prism_context* ctx, int32_t button)  try {
    return ctx && ctx->impl->input().mouse_down(button) ? 1 : 0;
} catch (...) { return 0; }

// ------------------------------------------------------------ immediate ----

void prism_set_next_window_pos(prism_context* ctx, float x, float y)  try {
    if (ctx) {
        ctx->impl->set_next_window_pos({x, y});
    }
} catch (...) { return; }

void prism_set_next_window_size(prism_context* ctx, float w, float h)  try {
    if (ctx) {
        ctx->impl->set_next_window_size({w, h});
    }
} catch (...) { return; }

int32_t prism_begin_panel(prism_context* ctx, const char* title)  try {
    return ctx && ctx->impl->begin_panel(title) ? 1 : 0;
} catch (...) { return 0; }

void prism_end_panel(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->end_panel();
    }
} catch (...) { return; }

void prism_text(prism_context* ctx, const char* text)  try {
    if (ctx) {
        ctx->impl->text(text);
    }
} catch (...) { return; }

void prism_text_colored(prism_context* ctx, prism_color color, const char* text)  try {
    if (ctx) {
        ctx->impl->text_colored(prism::Color{color.r, color.g, color.b, color.a}, text);
    }
} catch (...) { return; }

void prism_label(prism_context* ctx, const char* text)  try {
    prism_text(ctx, text);
} catch (...) { return; }

int32_t prism_button(prism_context* ctx, const char* label)  try {
    return ctx && ctx->impl->button(label) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_button_sized(prism_context* ctx, const char* label, float width, float height)  try {
    return ctx && ctx->impl->button_sized(label, {width, height}) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_invisible_button(prism_context* ctx, const char* str_id, float width,
                               float height)  try {
    return ctx && ctx->impl->invisible_button(str_id, {width, height}) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_checkbox(prism_context* ctx, const char* label, int32_t* value)  try {
    if (!ctx || !value) {
        return 0;
    }
    bool v = *value != 0;
    const bool changed = ctx->impl->checkbox(label, &v);
    *value = v ? 1 : 0;
    return changed ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_slider_float(prism_context* ctx, const char* label, float* value, float v_min,
                           float v_max, const char* fmt)  try {
    return ctx && value && ctx->impl->slider_float(label, value, v_min, v_max, fmt) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_slider_float_sized(prism_context* ctx, const char* label, float* value,
                                 float v_min, float v_max, float width, const char* fmt)  try {
    return ctx && value &&
                   ctx->impl->slider_float_sized(label, value, v_min, v_max, width, fmt)
               ? 1
               : 0;
} catch (...) { return 0; }

int32_t prism_input_text(prism_context* ctx, const char* label, char* buf, size_t buf_size)  try {
    return ctx && buf && ctx->impl->input_text(label, buf, buf_size) ? 1 : 0;
} catch (...) { return 0; }

void prism_progress_bar(prism_context* ctx, float fraction, float width,
                        const char* overlay_text)  try {
    if (ctx) {
        ctx->impl->progress_bar(fraction, width, overlay_text);
    }
} catch (...) { return; }

void prism_separator(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->separator();
    }
} catch (...) { return; }

void prism_same_line(prism_context* ctx, float spacing)  try {
    if (ctx) {
        ctx->impl->same_line(spacing);
    }
} catch (...) { return; }

void prism_spacing(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->spacing();
    }
} catch (...) { return; }

// ------------------------------------------------------------ v3: C ABI ----

prism_status prism_scroll_begin(prism_context* ctx, const char* str_id, float height)  try {
    if (!ctx || !ctx->impl) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return ctx->impl->begin_scroll(str_id, height) ? PRISM_OK : PRISM_ERR_INVALID_ARGUMENT;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_scroll_end(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->end_scroll();
    }
} catch (...) { return; }

int32_t prism_collapsing(prism_context* ctx, const char* label, int32_t* open)  try {
    if (!ctx || !open) {
        return 0;
    }
    bool value = *open != 0;
    const bool visible = ctx->impl->collapsing(label, &value);
    *open = value ? 1 : 0;
    return visible ? 1 : 0;
} catch (...) { return 0; }

prism_status prism_tabs_begin(prism_context* ctx, const char* str_id)  try {
    if (!ctx) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return ctx->impl->begin_tabs(str_id) ? PRISM_OK : PRISM_ERR_INVALID_ARGUMENT;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

int32_t prism_tab(prism_context* ctx, const char* label, int32_t* selected)  try {
    if (!ctx || !selected) {
        return 0;
    }
    bool value = *selected != 0;
    const bool clicked = ctx->impl->tab(label, &value);
    *selected = value ? 1 : 0;
    return clicked ? 1 : 0;
} catch (...) { return 0; }

void prism_tabs_end(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->end_tabs();
    }
} catch (...) { return; }

int32_t prism_radio(prism_context* ctx, const char* label, int32_t* active)  try {
    if (!ctx || !active) {
        return 0;
    }
    bool value = *active != 0;
    const bool clicked = ctx->impl->radio(label, &value);
    *active = value ? 1 : 0;
    return clicked ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_combo(prism_context* ctx, const char* label, const char* const* items,
                    int32_t count, int32_t* current)  try {
    if (!ctx || !items || !current) {
        return 0;
    }
    int value = *current;
    const bool changed = ctx->impl->combo(label, items, count, &value);
    *current = value;
    return changed ? 1 : 0;
} catch (...) { return 0; }

void prism_tooltip(prism_context* ctx, const char* text)  try {
    if (ctx) {
        ctx->impl->tooltip(text);
    }
} catch (...) { return; }

void prism_set_item_tooltip(prism_context* ctx, const char* text)  try {
    if (ctx) {
        ctx->impl->set_item_tooltip(text);
    }
} catch (...) { return; }

void prism_toast(prism_context* ctx, int32_t kind, const char* message)  try {
    if (ctx) {
        ctx->impl->toast(kind, message);
    }
} catch (...) { return; }

int32_t prism_modal_begin(prism_context* ctx, const char* title)  try {
    return ctx && ctx->impl->begin_modal(title) ? 1 : 0;
} catch (...) { return 0; }

void prism_modal_end(prism_context* ctx)  try {
    if (ctx) {
        ctx->impl->end_modal();
    }
} catch (...) { return; }

void prism_sparkline(prism_context* ctx, const float* values, int32_t count, float width,
                     float height)  try {
    if (ctx && values) {
        ctx->impl->sparkline(values, count, width, height);
    }
} catch (...) { return; }

void prism_ring_gauge(prism_context* ctx, float fraction, float size, const char* caption,
                      const char* value_text)  try {
    if (ctx) {
        ctx->impl->ring_gauge(fraction, size, caption, value_text);
    }
} catch (...) { return; }

void prism_metric(prism_context* ctx, const char* label, const char* value,
                  const char* unit, float width)  try {
    if (ctx) {
        ctx->impl->metric(label, value, unit, width);
    }
} catch (...) { return; }

void prism_heading(prism_context* ctx, const char* text)  try {
    if (ctx) {
        ctx->impl->heading(text);
    }
} catch (...) { return; }

void prism_micro(prism_context* ctx, const char* text)  try {
    if (ctx) {
        ctx->impl->micro(text);
    }
} catch (...) { return; }

void prism_text_wrapped(prism_context* ctx, const char* text, float wrap_width)  try {
    if (ctx) {
        ctx->impl->text_wrapped(text, wrap_width);
    }
} catch (...) { return; }

void prism_set_cursor(prism_context* ctx, float x, float y)  try {
    if (ctx) {
        ctx->impl->set_cursor({x, y});
    }
} catch (...) { return; }

void prism_get_cursor(const prism_context* ctx, float* out_x, float* out_y)  try {
    const prism::Vec2 c = ctx ? ctx->impl->get_cursor() : prism::Vec2{};
    if (out_x) {
        *out_x = c.x;
    }
    if (out_y) {
        *out_y = c.y;
    }
} catch (...) { return; }

void prism_dummy(prism_context* ctx, float width, float height)  try {
    if (ctx) {
        ctx->impl->dummy({width, height});
    }
} catch (...) { return; }

void prism_canvas_rect_filled(prism_context* ctx, prism_rect rect, prism_color color,
                              float rounding)  try {
    if (ctx) {
        ctx->impl->canvas_rect_filled(prism::Rect{rect.x, rect.y, rect.width, rect.height},
                                      prism::Color{color.r, color.g, color.b, color.a}, rounding);
    }
} catch (...) { return; }

void prism_canvas_rect_gradient(prism_context* ctx, prism_rect rect, prism_color top,
                                prism_color bottom, float rounding)  try {
    if (ctx) {
        ctx->impl->canvas_rect_gradient(
            prism::Rect{rect.x, rect.y, rect.width, rect.height},
            prism::Color{top.r, top.g, top.b, top.a},
            prism::Color{bottom.r, bottom.g, bottom.b, bottom.a}, rounding);
    }
} catch (...) { return; }

void prism_canvas_rect(prism_context* ctx, prism_rect rect, prism_color color,
                       float rounding, float thickness)  try {
    if (ctx) {
        ctx->impl->canvas_rect(prism::Rect{rect.x, rect.y, rect.width, rect.height},
                               prism::Color{color.r, color.g, color.b, color.a}, rounding,
                               thickness);
    }
} catch (...) { return; }

void prism_canvas_line(prism_context* ctx, float x0, float y0, float x1, float y1,
                       prism_color color, float thickness)  try {
    if (ctx) {
        ctx->impl->canvas_line({x0, y0}, {x1, y1},
                               prism::Color{color.r, color.g, color.b, color.a}, thickness);
    }
} catch (...) { return; }

void prism_canvas_text(prism_context* ctx, float x, float y, const char* text,
                       prism_color color, float scale)  try {
    if (ctx) {
        ctx->impl->canvas_text({x, y}, text,
                               prism::Color{color.r, color.g, color.b, color.a}, scale);
    }
} catch (...) { return; }

void prism_canvas_circle_filled(prism_context* ctx, float x, float y, float radius,
                                prism_color color)  try {
    if (ctx) {
        ctx->impl->canvas_circle_filled({x, y}, radius,
                                        prism::Color{color.r, color.g, color.b, color.a});
    }
} catch (...) { return; }

void prism_canvas_circle(prism_context* ctx, float x, float y, float radius,
                         prism_color color, float thickness)  try {
    if (ctx) {
        ctx->impl->canvas_circle({x, y}, radius,
                                 prism::Color{color.r, color.g, color.b, color.a},
                                 thickness);
    }
} catch (...) { return; }

void prism_canvas_arc(prism_context* ctx, float x, float y, float radius, float angle_min,
                      float angle_max, prism_color color, float thickness)  try {
    if (ctx) {
        ctx->impl->canvas_arc({x, y}, radius, angle_min, angle_max,
                              prism::Color{color.r, color.g, color.b, color.a}, thickness);
    }
} catch (...) { return; }

void prism_text_scaled(prism_context* ctx, const char* text, float scale)  try {
    if (ctx) {
        ctx->impl->text_scaled(text, scale);
    }
} catch (...) { return; }

int32_t prism_toggle(prism_context* ctx, const char* label, int32_t* value)  try {
    if (!ctx || !value) return 0;
    bool v = *value != 0;
    const bool clicked = ctx->impl->toggle(label, &v);
    *value = v ? 1 : 0;
    return clicked ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_segmented(prism_context* ctx, const char* str_id, const char* const* items,
                        int32_t count, int32_t* current)  try {
    return ctx && items && current &&
                   ctx->impl->segmented(str_id, items, int(count), current)
               ? 1
               : 0;
} catch (...) { return 0; }

int32_t prism_drag_float(prism_context* ctx, const char* label, float* value, float speed,
                         float v_min, float v_max, const char* fmt)  try {
    return ctx && value &&
                   ctx->impl->drag_float(label, value, speed, v_min, v_max, fmt)
               ? 1
               : 0;
} catch (...) { return 0; }

int32_t prism_slider_int(prism_context* ctx, const char* label, int32_t* value,
                         int32_t v_min, int32_t v_max)  try {
    return ctx && value && ctx->impl->slider_int(label, value, int(v_min), int(v_max))
               ? 1
               : 0;
} catch (...) { return 0; }

int32_t prism_slider_vertical(prism_context* ctx, const char* str_id, float* value,
                              float v_min, float v_max, float width, float height,
                              const char* fmt)  try {
    return ctx && value && ctx->impl->slider_vertical(str_id, value, v_min, v_max, width,
                                                      height, fmt)
               ? 1
               : 0;
} catch (...) { return 0; }

int32_t prism_slider_range(prism_context* ctx, const char* label, float* v_lo,
                           float* v_hi, float v_min, float v_max, const char* fmt)  try {
    return ctx && v_lo && v_hi &&
                   ctx->impl->slider_range(label, v_lo, v_hi, v_min, v_max, fmt)
               ? 1
               : 0;
} catch (...) { return 0; }

void prism_spinner(prism_context* ctx, const char* str_id, float radius, float thickness)  try {
    if (ctx) ctx->impl->spinner(str_id, radius, thickness);
} catch (...) { return; }

void prism_label_separator(prism_context* ctx, const char* text)  try {
    if (ctx) ctx->impl->label_separator(text);
} catch (...) { return; }

int32_t prism_button_variant(prism_context* ctx, const char* label, int32_t variant,
                             float width, float height)  try {
    return ctx && ctx->impl->button_variant(label, int(variant), {width, height}) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_card_begin(prism_context* ctx, const char* title, float width,
                         float height)  try {
    return ctx && ctx->impl->begin_card(title, {width, height}) ? 1 : 0;
} catch (...) { return 0; }

void prism_card_end(prism_context* ctx)  try {
    if (ctx) ctx->impl->end_card();
} catch (...) { return; }

void prism_theme_set_color(prism_context* ctx, const char* name, prism_color color)  try {
    if (ctx) {
        ctx->impl->theme_set_color(name,
                                   prism::Color{color.r, color.g, color.b, color.a});
    }
} catch (...) { return; }

void prism_theme_set_float(prism_context* ctx, const char* name, float value)  try {
    if (ctx) ctx->impl->theme_set_float(name, value);
} catch (...) { return; }

void prism_set_post_effect(prism_context* ctx, const char* name, float strength)  try {
    if (ctx) ctx->impl->set_post_effect(name, strength);
} catch (...) { return; }

void prism_set_custom_effect_glsl(prism_context* ctx, const char* source)  try {
    if (ctx) ctx->impl->set_custom_effect_glsl(source);
} catch (...) { return; }

void prism_set_custom_effect_hlsl(prism_context* ctx, const char* source) try {
    // Same slot: the string is the effect source in the active backend's
    // shading language (GLSL for OpenGL, HLSL for Direct3D 11).
    if (ctx) ctx->impl->set_custom_effect_glsl(source);
} catch (...) { return; }

void prism_indent(prism_context* ctx, float width) try {
    if (ctx) ctx->impl->indent(width);
} catch (...) { return; }

void prism_unindent(prism_context* ctx, float width) try {
    if (ctx) ctx->impl->unindent(width);
} catch (...) { return; }

int32_t prism_tree_node(prism_context* ctx, const char* label, int32_t* open) try {
    if (!ctx || !open) return 0;
    bool v = *open != 0;
    const bool visible = ctx->impl->tree_node(label, &v);
    *open = v ? 1 : 0;
    return visible ? 1 : 0;
} catch (...) { return 0; }

void prism_tree_pop(prism_context* ctx) try {
    if (ctx) ctx->impl->tree_pop();
} catch (...) { return; }

int32_t prism_menu_bar_begin(prism_context* ctx) try {
    return ctx && ctx->impl->begin_menu_bar() ? 1 : 0;
} catch (...) { return 0; }

void prism_menu_bar_end(prism_context* ctx) try {
    if (ctx) ctx->impl->end_menu_bar();
} catch (...) { return; }

int32_t prism_menu_begin(prism_context* ctx, const char* label) try {
    return ctx && ctx->impl->begin_menu(label) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_menu_item(prism_context* ctx, const char* label, const char* shortcut,
                        int32_t selected) try {
    return ctx && ctx->impl->menu_item(label, shortcut, selected != 0) ? 1 : 0;
} catch (...) { return 0; }

void prism_menu_end(prism_context* ctx) try {
    if (ctx) ctx->impl->end_menu();
} catch (...) { return; }

int32_t prism_table_begin(prism_context* ctx, const char* str_id,
                          const char* const* headers, int32_t columns) try {
    return ctx && ctx->impl->begin_table(str_id, headers, int(columns)) ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_table_next_row(prism_context* ctx) try {
    return ctx && ctx->impl->table_next_row() ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_table_next_column(prism_context* ctx) try {
    return ctx && ctx->impl->table_next_column() ? 1 : 0;
} catch (...) { return 0; }

void prism_table_end(prism_context* ctx) try {
    if (ctx) ctx->impl->end_table();
} catch (...) { return; }

void prism_set_custom_effect_spirv(prism_context* ctx, const void* words,
                                   size_t word_bytes)  try {
    if (ctx) ctx->impl->set_custom_effect_spirv(words, word_bytes);
} catch (...) { return; }

prism_rect prism_get_item_rect(const prism_context* ctx)  try {
    if (!ctx) {
        return prism_rect{0, 0, 0, 0};
    }
    const prism::Rect r = ctx->impl->last_item_rect();
    return prism_rect{r.x, r.y, r.width, r.height};
} catch (...) { return {}; }

int32_t prism_is_item_hovered(const prism_context* ctx)  try {
    return ctx && ctx->impl->last_item_hovered() ? 1 : 0;
} catch (...) { return 0; }

int32_t prism_is_item_active(const prism_context* ctx)  try {
    return ctx && ctx->impl->last_item_active() ? 1 : 0;
} catch (...) { return 0; }

// ------------------------------------------------------------- rendering ----

void prism_get_draw_data(prism_context* ctx, prism_draw_data* out_data)  try {
    if (!ctx || !out_data) {
        return;
    }
    mirror_draw_data(ctx);
    *out_data = ctx->draw_data;
} catch (...) { return; }

prism_status prism_render_software(prism_context* ctx, uint8_t* rgba, uint32_t width,
                                   uint32_t height, uint32_t stride)  try {
    if (!ctx || !rgba || width == 0 || height == 0) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    ctx->impl->render_software(rgba, int(width), int(height), int(stride));
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_status prism_write_png(const char* path, const uint8_t* rgba, uint32_t width,
                             uint32_t height, uint32_t stride)  try {
    if (!path || !rgba || width == 0 || height == 0) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return prism::r::write_png(path, rgba, width, height, stride) ? PRISM_OK : PRISM_ERR_IO;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

// -------------------------------------------------------------- retained ----

prism_window* prism_window_create(const char* title, float width, float height)  try {
    auto* window = new (std::nothrow) prism_window();
    if (!window) {
        return nullptr;
    }
    window->impl = std::make_unique<prism::rt::Window>(title ? title : "Window", width,
                                                       height);
    return window;
} catch (...) { return nullptr; }

void prism_window_destroy(prism_window* window)  try {
    if (!window) {
        return;
    }
    for (prism_widget* handle : window->widget_handles) {
        delete handle;
    }
    for (prism_layout* layout : window->layout_handles) {
        delete layout;
    }
    delete window;
} catch (...) { return; }

prism_status prism_window_set_layout(prism_window* window, prism_layout* layout)  try {
    if (!window || !layout || layout->attached) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    window->impl->set_layout(std::move(layout->impl));
    layout->attached = true;
    window->layout_handles.push_back(layout);
    for (prism_widget* child : layout->children) {
        child->attached = true;
        window->widget_handles.push_back(child);
    }
    layout->children.clear();
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_layout* prism_vlayout_create(void)  try {
    auto* layout = new (std::nothrow) prism_layout();
    if (layout) {
        layout->impl = std::make_unique<prism::rt::Layout>(prism::rt::Layout::Axis::Vertical);
    }
    return layout;
} catch (...) { return nullptr; }

prism_layout* prism_hlayout_create(void)  try {
    auto* layout = new (std::nothrow) prism_layout();
    if (layout) {
        layout->impl =
            std::make_unique<prism::rt::Layout>(prism::rt::Layout::Axis::Horizontal);
    }
    return layout;
} catch (...) { return nullptr; }

void prism_layout_destroy(prism_layout* layout)  try {
    if (!layout || layout->attached) {
        return;
    }
    for (prism_widget* child : layout->children) {
        delete child;
    }
    delete layout;
} catch (...) { return; }

prism_status prism_layout_add(prism_layout* layout, prism_widget* child)  try {
    if (!layout || !child || child->attached || !child->owned) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    child->raw = child->owned.get();
    layout->impl->add(std::move(child->owned));
    layout->children.push_back(child);
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_layout_set_padding(prism_layout* layout, float padding)  try {
    if (layout && layout->impl) {
        layout->impl->set_padding(padding);
    }
} catch (...) { return; }

void prism_layout_set_spacing(prism_layout* layout, float spacing)  try {
    if (layout && layout->impl) {
        layout->impl->set_spacing(spacing);
    }
} catch (...) { return; }

prism_widget* prism_label_create(const char* text)  try {
    auto* handle = new (std::nothrow) prism_widget();
    if (!handle) {
        return nullptr;
    }
    handle->owned = std::make_unique<prism::rt::Label>(text ? text : "");
    handle->raw = handle->owned.get();
    return handle;
} catch (...) { return nullptr; }

prism_widget* prism_button_create(const char* label)  try {
    auto* handle = new (std::nothrow) prism_widget();
    if (!handle) {
        return nullptr;
    }
    auto button = std::make_unique<prism::rt::Button>(label ? label : "");
    button->set_on_clicked([handle]() {
        if (handle->callback) {
            handle->callback(handle, handle->user_data);
        }
    });
    handle->raw = button.get();
    handle->owned = std::move(button);
    return handle;
} catch (...) { return nullptr; }

prism_widget* prism_checkbox_create(const char* label, int32_t initial_value)  try {
    auto* handle = new (std::nothrow) prism_widget();
    if (!handle) {
        return nullptr;
    }
    auto checkbox =
        std::make_unique<prism::rt::Checkbox>(label ? label : "", initial_value != 0);
    checkbox->set_on_changed([handle](bool value) {
        if (handle->callback) {
            handle->callback(handle, handle->user_data);
        }
        (void)value;
    });
    handle->raw = checkbox.get();
    handle->owned = std::move(checkbox);
    return handle;
} catch (...) { return nullptr; }

prism_widget* prism_slider_float_create(const char* label, float initial_value, float v_min,
                                        float v_max)  try {
    auto* handle = new (std::nothrow) prism_widget();
    if (!handle) {
        return nullptr;
    }
    auto slider = std::make_unique<prism::rt::SliderFloat>(label ? label : "", initial_value,
                                                           v_min, v_max);
    slider->set_on_changed([handle](float value) {
        if (handle->callback) {
            handle->callback(handle, handle->user_data);
        }
        (void)value;
    });
    handle->raw = slider.get();
    handle->owned = std::move(slider);
    return handle;
} catch (...) { return nullptr; }

void prism_widget_destroy(prism_widget* widget)  try {
    if (!widget) {
        return;
    }
    if (widget->attached) {
        PRISM_LOG_WARN("prism_widget_destroy: widget is owned by its window; ignoring");
        return;
    }
    delete widget;
} catch (...) { return; }

void prism_widget_set_callback(prism_widget* widget, prism_widget_callback callback,
                               void* user_data)  try {
    if (widget) {
        widget->callback = callback;
        widget->user_data = user_data;
    }
} catch (...) { return; }

void prism_checkbox_set_value(prism_widget* widget, int32_t value)  try {
    if (widget && widget->raw) {
        static_cast<prism::rt::Checkbox*>(widget->raw)->set_value(value != 0);
    }
} catch (...) { return; }

int32_t prism_checkbox_get_value(const prism_widget* widget)  try {
    if (widget && widget->raw) {
        return static_cast<prism::rt::Checkbox*>(widget->raw)->value() ? 1 : 0;
    }
    return 0;
} catch (...) { return 0; }

void prism_slider_set_value(prism_widget* widget, float value)  try {
    if (widget && widget->raw) {
        static_cast<prism::rt::SliderFloat*>(widget->raw)->set_value(value);
    }
} catch (...) { return; }

float prism_slider_get_value(const prism_widget* widget)  try {
    if (widget && widget->raw) {
        return static_cast<prism::rt::SliderFloat*>(widget->raw)->value();
    }
    return 0.0f;
} catch (...) { return 0; }

prism_rect prism_widget_get_rect(const prism_widget* widget)  try {
    if (widget && widget->raw) {
        const prism::Rect r = widget->raw->rect();
        return prism_rect{r.x, r.y, r.width, r.height};
    }
    return prism_rect{0.0f, 0.0f, 0.0f, 0.0f};
} catch (...) { return {}; }

void prism_window_handle_event(prism_window* window, const prism_event* event)  try {
    if (window && event) {
        window->impl->handle_event(*event);
    }
} catch (...) { return; }

prism_status prism_window_layout(prism_window* window)  try {
    if (!window) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    window->impl->layout();
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_status prism_window_paint(prism_window* window)  try {
    if (!window) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    window->impl->paint();
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_window_get_draw_data(prism_window* window, prism_draw_data* out_data)  try {
    if (window && out_data) {
        mirror_window_draw_data(window, out_data);
    }
} catch (...) { return; }

prism_status prism_window_render_software(prism_window* window, uint8_t* rgba, uint32_t width,
                                          uint32_t height, uint32_t stride)  try {
    if (!window || !rgba || width == 0 || height == 0) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    window->impl->render_software(rgba, int(width), int(height), int(stride));
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

// -------------------------------------------------------------- platform ----

prism_status prism_platform_window_create(const prism_window_config* config,
                                          prism_platform_window** out_window)  try {
    if (!config || !out_window) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    *out_window = nullptr;
    if (!valid_size(config->struct_size, sizeof(prism_window_config))) {
        return PRISM_ERR_ABI_MISMATCH;
    }
    prism_status status = PRISM_OK;
    auto window = prism::plat::create_window(*config, &status);
    if (!window) {
        return status != PRISM_OK ? status : PRISM_ERR_PLATFORM;
    }
    auto* handle = new (std::nothrow) prism_platform_window();
    if (!handle) {
        return PRISM_ERR_OUT_OF_MEMORY;
    }
    handle->impl = std::move(window);
    *out_window = handle;
    return PRISM_OK;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_platform_window_destroy(prism_platform_window* window)  try {
    delete window;
} catch (...) { return; }

int32_t prism_platform_window_should_close(const prism_platform_window* window)  try {
    return window && window->impl->should_close() ? 1 : 0;
} catch (...) { return 0; }

void prism_platform_window_request_close(prism_platform_window* window)  try {
    if (window) {
        window->impl->request_close();
    }
} catch (...) { return; }

uint32_t prism_platform_window_poll_events(prism_platform_window* window, prism_event* out_events,
                                           uint32_t max_events)  try {
    if (!window) {
        return 0;
    }
    return window->impl->poll_events(out_events, max_events);
} catch (...) { return 0; }

prism_status prism_platform_window_present(prism_platform_window* window, const uint8_t* rgba,
                                           uint32_t width, uint32_t height, uint32_t stride)  try {
    if (!window) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return window->impl->present(rgba, width, height, stride);
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

void prism_platform_window_get_size(const prism_platform_window* window, float* out_width,
                                    float* out_height)  try {
    if (!window) {
        return;
    }
    float w = 0.0f, h = 0.0f;
    window->impl->size(w, h);
    if (out_width) {
        *out_width = w;
    }
    if (out_height) {
        *out_height = h;
    }
} catch (...) { return; }

const char* prism_platform_window_backend(const prism_platform_window* window)  try {
    return window ? window->impl->backend_name() : "none";
} catch (...) { return nullptr; }

prism_status prism_platform_window_push_event(prism_platform_window* window,
                                              const prism_event* event)  try {
    if (!window || !event) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return window->impl->push_event(*event);
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

// ------------------------------------------------------------------ GPU ----

struct prism_gpu_device {
    std::unique_ptr<prism::gpu::Device> impl;
    uint32_t width = 0, height = 0;
};

prism_gpu_device* prism_gpu_device_create(prism_platform_window* window, prism_gpu_api api,
                                          uint32_t width, uint32_t height)  try {
    if (!window || !window->impl) {
        return nullptr;
    }
    void* native_display = window->impl->native_display();
    void* native_window = window->impl->native_window();
    if (!native_window) {
        return nullptr; // headless window: no GPU surface
    }
    auto dev = prism::gpu::create_device(static_cast<prism::gpu::Api>(api), native_display,
                                         native_window, int(width), int(height));
    if (!dev) {
        return nullptr;
    }
    auto* out = new (std::nothrow) prism_gpu_device;
    if (!out) {
        return nullptr;
    }
    out->impl = std::move(dev);
    out->width = width > 0 ? width : 1;
    out->height = height > 0 ? height : 1;
    return out;
} catch (...) { return nullptr; }

void prism_gpu_device_destroy(prism_gpu_device* device)  try {
    delete device;
} catch (...) { return; }

const char* prism_gpu_device_backend(const prism_gpu_device* device)  try {
    return device && device->impl ? device->impl->name() : "none";
} catch (...) { return nullptr; }

prism_status prism_gpu_device_resize(prism_gpu_device* device, uint32_t width,
                                     uint32_t height)  try {
    if (!device || !device->impl || width == 0 || height == 0) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    device->width = width;
    device->height = height;
    return device->impl->resize(int(width), int(height)) ? PRISM_OK : PRISM_ERR_PLATFORM;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_status prism_gpu_device_render(prism_gpu_device* device, prism_context* ctx)  try {
    if (!device || !device->impl || !ctx || !ctx->impl) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    const prism::im::Context& c = *ctx->impl;
    const float scale = c.display_width() > 0.0f ? float(device->width) / c.display_width()
                                                 : 1.0f;
    const prism::r::Font& font = c.font();
    prism::gpu::AtlasTexture atlas{font.atlas_pixels(), font.atlas_width(),
                                   font.atlas_height()};
    return device->impl->render(c.draw_list(), atlas, scale, c.theme().window_bg)
               ? PRISM_OK
               : PRISM_ERR_PLATFORM;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

prism_status prism_gpu_device_present(prism_gpu_device* device)  try {
    if (!device || !device->impl) {
        return PRISM_ERR_INVALID_ARGUMENT;
    }
    return device->impl->present() ? PRISM_OK : PRISM_ERR_PLATFORM;
} catch (...) { return PRISM_ERR_OUT_OF_MEMORY; }

} // extern "C"
