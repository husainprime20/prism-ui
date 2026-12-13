/*
 * prismgui.h — PRISMGUI stable C ABI.
 *
 * PRISMGUI is a universal cross-language GUI framework: one rendering engine,
 * one component ecosystem, many programming languages.  This header is the
 * single interoperability contract: every language binding (C, C++, Python,
 * C#, Rust, ...) talks to the engine through these functions.
 *
 * ABI stability rules
 * -------------------
 *  - Functions are never removed or reordered within a major ABI version;
 *    new functions are appended and new fields are appended to structs that
 *    carry a leading `struct_size` field.
 *  - All structs passed by pointer into the library that may grow in the
 *    future start with `uint32_t struct_size`; callers must set it to
 *    `sizeof(struct)` so the library can stay compatible with older callers.
 *  - Opaque handles (`prism_context`, ...) are only ever used through the
 *    functions declared here.
 *
 * Threading model
 * ---------------
 *  - A `prism_context` (and every retained object) is single-threaded: all
 *    calls that touch the same context/objects must come from the thread
 *    that created them.  Distinct contexts may be used from distinct
 *    threads concurrently.
 *
 * Coordinate system: origin at the top-left, y grows downwards, logical
 * pixels.  Colors are straight-alpha RGBA with components in [0, 1]; the
 * packed RGBA8 form is 0xAABBGGRR-free and defined by `prism_color_to_rgba8`
 * as (r<<24)|(g<<16)|(b<<8)|a in native byte-independent ordering via the
 * documented shifts, i.e. byte order in memory on a little-endian machine is
 * R,G,B,A.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef PRISMGUI_PRISMGUI_H
#define PRISMGUI_PRISMGUI_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32) || defined(__CYGWIN__)
#  if defined(PRISM_BUILD_SHARED)
#    define PRISM_API __declspec(dllexport)
#  elif defined(PRISM_USE_SHARED)
#    define PRISM_API __declspec(dllimport)
#  else
#    define PRISM_API
#  endif
#elif defined(__GNUC__) || defined(__clang__)
#  define PRISM_API __attribute__((visibility("default")))
#else
#  define PRISM_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Versioning                                                          */
/* ------------------------------------------------------------------ */

/** Incremented on incompatible C ABI changes. */
#define PRISM_ABI_VERSION 1

#define PRISM_VERSION_MAJOR 0
#define PRISM_VERSION_MINOR 1
#define PRISM_VERSION_PATCH 0

/** The ABI version the library was compiled with. */
PRISM_API uint32_t prism_abi_version(void);
/** Human-readable version string, e.g. "0.1.0". */
PRISM_API const char *prism_version_string(void);

/* ------------------------------------------------------------------ */
/* Status codes and error handling                                     */
/* ------------------------------------------------------------------ */

typedef enum prism_status {
    PRISM_OK = 0,
    PRISM_ERR_INVALID_ARGUMENT = 1,
    PRISM_ERR_OUT_OF_MEMORY = 2,
    PRISM_ERR_UNSUPPORTED = 3,
    PRISM_ERR_IO = 4,
    PRISM_ERR_FONT = 5,
    PRISM_ERR_PLATFORM = 6,
    PRISM_ERR_ABI_MISMATCH = 7,
    PRISM_ERR_STATE = 8,
    PRISM_ERR_NOT_FOUND = 9
} prism_status;

/** Stable string description of a status code ("PRISM_OK", ...). */
PRISM_API const char *prism_status_string(prism_status status);

/* ------------------------------------------------------------------ */
/* Basic types                                                         */
/* ------------------------------------------------------------------ */

typedef struct prism_vec2 {
    float x, y;
} prism_vec2;

typedef struct prism_rect {
    float x, y, width, height;
} prism_rect;

/** Straight-alpha RGBA, each component in [0, 1]. */
typedef struct prism_color {
    float r, g, b, a;
} prism_color;

PRISM_API prism_color prism_color_rgba8(uint8_t r, uint8_t g, uint8_t b, uint8_t a);
/** Packs to 0xRRGGBBAA (big-endian bit layout; bytes R,G,B,A when written LE). */
PRISM_API uint32_t prism_color_to_rgba8(prism_color c);

/* ------------------------------------------------------------------ */
/* Events                                                              */
/* ------------------------------------------------------------------ */

typedef enum prism_event_type {
    PRISM_EVENT_NONE = 0,
    PRISM_EVENT_MOUSE_MOVE = 1,
    PRISM_EVENT_MOUSE_BUTTON = 2,
    PRISM_EVENT_MOUSE_SCROLL = 3,
    PRISM_EVENT_KEY = 4,
    PRISM_EVENT_TEXT = 5,
    PRISM_EVENT_WINDOW_RESIZE = 6,
    PRISM_EVENT_WINDOW_CLOSE = 7
} prism_event_type;

typedef enum prism_mouse_button {
    PRISM_MOUSE_BUTTON_LEFT = 0,
    PRISM_MOUSE_BUTTON_RIGHT = 1,
    PRISM_MOUSE_BUTTON_MIDDLE = 2,
    PRISM_MOUSE_BUTTON_COUNT = 3
} prism_mouse_button;

typedef enum prism_key {
    PRISM_KEY_NONE = 0,
    PRISM_KEY_ESCAPE = 1,
    PRISM_KEY_ENTER = 2,
    PRISM_KEY_TAB = 3,
    PRISM_KEY_BACKSPACE = 4,
    PRISM_KEY_DELETE = 5,
    PRISM_KEY_LEFT = 6,
    PRISM_KEY_RIGHT = 7,
    PRISM_KEY_UP = 8,
    PRISM_KEY_DOWN = 9,
    PRISM_KEY_HOME = 10,
    PRISM_KEY_END = 11,
    PRISM_KEY_PAGE_UP = 12,
    PRISM_KEY_PAGE_DOWN = 13,
    PRISM_KEY_SPACE = 14
} prism_key;

typedef enum prism_mod {
    PRISM_MOD_NONE = 0,
    PRISM_MOD_SHIFT = 1,
    PRISM_MOD_CTRL = 2,
    PRISM_MOD_ALT = 4
} prism_mod;

/** Maximum UTF-8 bytes carried by a PRISM_EVENT_TEXT event (excl. NUL). */
#define PRISM_EVENT_TEXT_MAX 8

/**
 * A single input / window event.  Fixed-size POD; safe to pass across the
 * ABI and to store in queues.  `data` is selected by `type`.
 */
typedef struct prism_event {
    uint32_t type;  /**< prism_event_type */
    uint32_t flags; /**< prism_mod bitset (for key events) */
    union {
        struct {
            float x, y;
        } mouse_move; /**< PRISM_EVENT_MOUSE_MOVE */
        struct {
            float x, y;
            int32_t button;  /**< prism_mouse_button */
            int32_t pressed; /**< 1 = down, 0 = up */
        } mouse_button;      /**< PRISM_EVENT_MOUSE_BUTTON */
        struct {
            float dx, dy;
        } mouse_scroll; /**< PRISM_EVENT_MOUSE_SCROLL */
        struct {
            int32_t key;     /**< prism_key */
            int32_t pressed; /**< 1 = down, 0 = up */
        } key;               /**< PRISM_EVENT_KEY */
        struct {
            char utf8[PRISM_EVENT_TEXT_MAX];
        } text; /**< PRISM_EVENT_TEXT, NUL-terminated UTF-8 */
        struct {
            float width, height;
        } resize; /**< PRISM_EVENT_WINDOW_RESIZE */
    } data;
} prism_event;

/* ------------------------------------------------------------------ */
/* Draw data (backend-neutral output)                                  */
/* ------------------------------------------------------------------ */

typedef struct prism_vertex {
    float x, y;   /**< screen position, logical pixels */
    float u, v;   /**< texture coordinates in [0, 1] */
    uint32_t rgba; /**< 0xRRGGBBAA vertex color */
} prism_vertex;

typedef struct prism_draw_cmd {
    prism_rect clip_rect;
    uint32_t index_offset; /**< first index in the shared index buffer */
    uint32_t index_count;
    uint32_t texture_id; /**< 0 = solid fill; otherwise atlas/texture id */
} prism_draw_cmd;

/**
 * One frame of geometry, expressed so that any rendering backend (OpenGL,
 * Vulkan, D3D, Metal, software) can consume it without engine internals.
 * The referenced buffers are owned by the context and remain valid until
 * the next call to prism_begin_frame() on that context.
 */
typedef struct prism_draw_data {
    const prism_vertex *vertices;
    uint32_t vertex_count;
    const uint16_t *indices;
    uint32_t index_count;
    const prism_draw_cmd *commands;
    uint32_t command_count;
    float display_width, display_height;
    /** texture size of texture_id 1 (font atlas); 0 if none */
    uint32_t atlas_width, atlas_height;
} prism_draw_data;

/* ------------------------------------------------------------------ */
/* Context lifecycle and frame loop                                    */
/* ------------------------------------------------------------------ */

/** Opaque immediate-mode context: input state, styling, draw list. */
typedef struct prism_context prism_context;

typedef struct prism_config {
    uint32_t struct_size;   /**< set to sizeof(prism_config) */
    const char *font_path;  /**< optional TTF path; NULL = built-in default font */
    float font_size;        /**< logical pixels; 0 = 16.0 */
    const char *theme_name; /**< "dark" (default) or "light" */
    /**
     * Device scale the framebuffers will be rendered at (2.0 = supersampled
     * 2x output / HiDPI).  The font atlas is rasterized at font_size *
     * dpi_scale so scaled output keeps crisp text; all layout stays in
     * logical pixels.  0 = 1.0.
     */
    float dpi_scale;
} prism_config;

typedef struct prism_frame_params {
    uint32_t struct_size; /**< set to sizeof(prism_frame_params) */
    float display_width, display_height;
    float dpi_scale;  /**< 1.0 = 96 DPI logical pixels */
    double time_seconds; /**< monotonic time, used for animation */
} prism_frame_params;

/** Creates a context.  `cfg` may be NULL for defaults. */
PRISM_API prism_status prism_create(const prism_config *cfg, prism_context **out_ctx);
PRISM_API void prism_destroy(prism_context *ctx);

PRISM_API void prism_begin_frame(prism_context *ctx, const prism_frame_params *params);
PRISM_API void prism_end_frame(prism_context *ctx);
/** Injects an input/window event; call between frames or before widgets. */
PRISM_API void prism_push_event(prism_context *ctx, const prism_event *event);

/** Selects the active theme ("dark" / "light"). */
PRISM_API prism_status prism_set_theme(prism_context *ctx, const char *theme_name);
/** Mouse position in logical pixels for the current frame. */
PRISM_API prism_vec2 prism_get_mouse_pos(const prism_context *ctx);
/** True while the given mouse button is held. */
PRISM_API int32_t prism_is_mouse_down(const prism_context *ctx, int32_t button);

/* ------------------------------------------------------------------ */
/* Immediate-mode API                                                  */
/* ------------------------------------------------------------------ */

/** Position for the next prism_begin_panel(); persistent once shown. */
PRISM_API void prism_set_next_window_pos(prism_context *ctx, float x, float y);
/** Size for the next prism_begin_panel(); (0, 0) = auto-fit content. */
PRISM_API void prism_set_next_window_size(prism_context *ctx, float w, float h);

/**
 * Begins a titled panel (window).  Returns 1 if content is visible and the
 * caller should submit widgets before prism_end_panel().  The panel is
 * movable by its title bar and remembered across frames by `title`.
 */
PRISM_API int32_t prism_begin_panel(prism_context *ctx, const char *title);
PRISM_API void prism_end_panel(prism_context *ctx);

PRISM_API void prism_text(prism_context *ctx, const char *text);
PRISM_API void prism_text_colored(prism_context *ctx, prism_color color, const char *text);
PRISM_API void prism_label(prism_context *ctx, const char *text); /**< alias of prism_text */

/** Returns 1 the frame the button is released over. */
PRISM_API int32_t prism_button(prism_context *ctx, const char *label);
/** Button with explicit size (width/height <= 0 = default). */
PRISM_API int32_t prism_button_sized(prism_context *ctx, const char *label, float width, float height);
/** Hit target with no visuals (custom rows, nav items, card clicks). */
PRISM_API int32_t prism_invisible_button(prism_context *ctx, const char *str_id,
                                         float width, float height);

/** Toggles *value on click; returns 1 when the value changed. */
PRISM_API int32_t prism_checkbox(prism_context *ctx, const char *label, int32_t *value);

/**
 * Float slider bound to [*v_min, *v_max]; returns 1 while the value is being
 * changed (dragging).  `fmt` is a printf-style float format, e.g. "%.2f".
 */
PRISM_API int32_t prism_slider_float(prism_context *ctx, const char *label,
                                     float *value, float v_min, float v_max,
                                     const char *fmt);
/** Explicit-width slider (app chrome, sidebars).  width 0 = full row. */
PRISM_API int32_t prism_slider_float_sized(prism_context *ctx, const char *label,
                                           float *value, float v_min, float v_max,
                                           float width, const char *fmt);

/**
 * Single-line text editor bound to `buf` (UTF-8, NUL-terminated).  Returns 1
 * when the contents changed this frame.
 */
PRISM_API int32_t prism_input_text(prism_context *ctx, const char *label,
                                   char *buf, size_t buf_size);

PRISM_API void prism_progress_bar(prism_context *ctx, float fraction,
                                  float width, const char *overlay_text);
PRISM_API void prism_separator(prism_context *ctx);
/** Places the next widget on the same line; spacing < 0 = theme default. */
PRISM_API void prism_same_line(prism_context *ctx, float spacing);
PRISM_API void prism_spacing(prism_context *ctx);

/* ------------------------------------------------------------------ */
/* v3: structure (scrolling, sections, tabs, choices)                  */
/* ------------------------------------------------------------------ */

/** Scrollable region; widgets submitted until prism_scroll_end() lay out
 *  inside `height` pixels with smooth animated scrolling + a scrollbar.
 *  Returns PRISM_OK. */
PRISM_API prism_status prism_scroll_begin(prism_context *ctx, const char *str_id,
                                          float height);
PRISM_API void prism_scroll_end(prism_context *ctx);
/** Collapsing section header.  `*open` persists across frames; returns 1
 *  while the content is visible. */
PRISM_API int32_t prism_collapsing(prism_context *ctx, const char *label, int32_t *open);
/** Tab bar: prism_tabs_begin / prism_tab* / prism_tabs_end (animated
 *  indicator).  `prism_tab` returns 1 when the tab was clicked this frame. */
PRISM_API prism_status prism_tabs_begin(prism_context *ctx, const char *str_id);
PRISM_API int32_t prism_tab(prism_context *ctx, const char *label, int32_t *selected);
PRISM_API void prism_tabs_end(prism_context *ctx);
/** Radio button; returns 1 when clicked. */
PRISM_API int32_t prism_radio(prism_context *ctx, const char *label, int32_t *active);
/** Dropdown selector over `count` items; returns 1 when the value changed. */
PRISM_API int32_t prism_combo(prism_context *ctx, const char *label,
                              const char *const *items, int32_t count, int32_t *current);

/* ------------------------------------------------------------------ */
/* v3: feedback & overlays                                             */
/* ------------------------------------------------------------------ */

PRISM_API void prism_tooltip(prism_context *ctx, const char *text);
/** Tooltip for the previous widget, shown after a short hover delay. */
PRISM_API void prism_set_item_tooltip(prism_context *ctx, const char *text);
/** Transient notification toast: kind 0 info, 1 ok, 2 warn, 3 error. */
PRISM_API void prism_toast(prism_context *ctx, int32_t kind, const char *message);
/** Centered modal dialog; 1 while open.  Widgets go inside until
 *  prism_modal_end().  One modal at a time. */
PRISM_API int32_t prism_modal_begin(prism_context *ctx, const char *title);
PRISM_API void prism_modal_end(prism_context *ctx);

/* ------------------------------------------------------------------ */
/* v3: data visualization & typography                                 */
/* ------------------------------------------------------------------ */

PRISM_API void prism_sparkline(prism_context *ctx, const float *values, int32_t count,
                               float width, float height);
/** Ring gauge (radial progress).  `caption` inside the ring, `value_text`
 *  below it. */
PRISM_API void prism_ring_gauge(prism_context *ctx, float fraction, float size,
                                const char *caption, const char *value_text);
/** Metric card (label / big value / unit).  `width` 0 = half content width. */
PRISM_API void prism_metric(prism_context *ctx, const char *label, const char *value,
                            const char *unit, float width);
PRISM_API void prism_heading(prism_context *ctx, const char *text);
/** Tracked small caps (letter-spaced uppercase). */
PRISM_API void prism_micro(prism_context *ctx, const char *text);
PRISM_API void prism_text_wrapped(prism_context *ctx, const char *text, float wrap_width);

/* ------------------------------------------------------------------ */
/* v3: layout & canvas                                                 */
/* ------------------------------------------------------------------ */

/** Absolute cursor placement inside the current panel body. */
PRISM_API void prism_set_cursor(prism_context *ctx, float x, float y);
PRISM_API void prism_get_cursor(const prism_context *ctx, float *out_x, float *out_y);
/** Reserves `width` x `height` of layout space. */
PRISM_API void prism_dummy(prism_context *ctx, float width, float height);
/** Raw drawing at absolute display coordinates (app chrome, custom
 *  surfaces).  Colors are straight-alpha RGBA floats in [0,1]. */
PRISM_API void prism_canvas_rect_filled(prism_context *ctx, prism_rect rect,
                                        prism_color color, float rounding);
/** Vertical gradient fill (top -> bottom). */
PRISM_API void prism_canvas_rect_gradient(prism_context *ctx, prism_rect rect,
                                          prism_color top, prism_color bottom,
                                          float rounding);
PRISM_API void prism_canvas_rect(prism_context *ctx, prism_rect rect, prism_color color,
                                 float rounding, float thickness);
PRISM_API void prism_canvas_line(prism_context *ctx, float x0, float y0, float x1,
                                 float y1, prism_color color, float thickness);
/** `scale` multiplies the text size (display numerals). */
PRISM_API void prism_canvas_text(prism_context *ctx, float x, float y, const char *text,
                                 prism_color color, float scale);
PRISM_API void prism_canvas_circle_filled(prism_context *ctx, float x, float y,
                                          float radius, prism_color color);
PRISM_API void prism_canvas_circle(prism_context *ctx, float x, float y, float radius,
                                   prism_color color, float thickness);
/** Arc: radians, 0 = 12 o'clock, positive = clockwise. */
PRISM_API void prism_canvas_arc(prism_context *ctx, float x, float y, float radius,
                                float angle_min, float angle_max, prism_color color,
                                float thickness);
/** Scaled flowing text at the cursor (display numerals). */
PRISM_API void prism_text_scaled(prism_context *ctx, const char *text, float scale);

/* --- v4 widgets: modern controls ------------------------------------- */
/** Pill toggle switch.  Returns nonzero when clicked. */
PRISM_API int32_t prism_toggle(prism_context *ctx, const char *label, int32_t *value);
/** Segmented control; `current` receives the selected index. */
PRISM_API int32_t prism_segmented(prism_context *ctx, const char *str_id,
                                  const char *const *items, int32_t count,
                                  int32_t *current);
/** Drag scalar — horizontal drag changes the value. */
PRISM_API int32_t prism_drag_float(prism_context *ctx, const char *label, float *value,
                                   float speed, float v_min, float v_max,
                                   const char *fmt);
PRISM_API int32_t prism_slider_int(prism_context *ctx, const char *label, int32_t *value,
                                   int32_t v_min, int32_t v_max);
PRISM_API int32_t prism_slider_vertical(prism_context *ctx, const char *str_id,
                                        float *value, float v_min, float v_max,
                                        float width, float height, const char *fmt);
/** Double-grab range slider. */
PRISM_API int32_t prism_slider_range(prism_context *ctx, const char *label, float *v_lo,
                                     float *v_hi, float v_min, float v_max,
                                     const char *fmt);
/** Animated loading spinner. */
PRISM_API void prism_spinner(prism_context *ctx, const char *str_id, float radius,
                             float thickness);
/** Tracked small caps + trailing hairline rule. */
PRISM_API void prism_label_separator(prism_context *ctx, const char *text);
/** 0 normal, 1 primary, 2 danger, 3 success, 4 outline. */
PRISM_API int32_t prism_button_variant(prism_context *ctx, const char *label,
                                       int32_t variant, float width, float height);
/** Card container (gradient surface).  title "" = bare. */
PRISM_API int32_t prism_card_begin(prism_context *ctx, const char *title, float width,
                                   float height);
PRISM_API void prism_card_end(prism_context *ctx);
/** Runtime theming — mutate the active theme by property name. */
PRISM_API void prism_theme_set_color(prism_context *ctx, const char *name,
                                     prism_color color);
PRISM_API void prism_theme_set_float(prism_context *ctx, const char *name, float value);

/* --- v5: menus, trees, tables ---------------------------------------- */
PRISM_API void prism_indent(prism_context *ctx, float width);
PRISM_API void prism_unindent(prism_context *ctx, float width);
/** Tree node; `open` receives the new state.  Returns visible (draw
 *  children while true, then call prism_tree_pop). */
PRISM_API int32_t prism_tree_node(prism_context *ctx, const char *label, int32_t *open);
PRISM_API void prism_tree_pop(prism_context *ctx);
PRISM_API int32_t prism_menu_bar_begin(prism_context *ctx);
PRISM_API void prism_menu_bar_end(prism_context *ctx);
/** Returns nonzero while the dropdown is open (draw items, then menu_end). */
PRISM_API int32_t prism_menu_begin(prism_context *ctx, const char *label);
/** Returns nonzero when the item is clicked (menu closes automatically). */
PRISM_API int32_t prism_menu_item(prism_context *ctx, const char *label,
                                  const char *shortcut, int32_t selected);
PRISM_API void prism_menu_end(prism_context *ctx);
PRISM_API int32_t prism_table_begin(prism_context *ctx, const char *str_id,
                                    const char *const *headers, int32_t columns);
PRISM_API int32_t prism_table_next_row(prism_context *ctx);
PRISM_API int32_t prism_table_next_column(prism_context *ctx);
PRISM_API void prism_table_end(prism_context *ctx);

/* --- post effects (screen-space shader pass) -------------------------- */
/** name: "none" | "scanlines" | "vignette" | "noise" | "crt".  strength 0..1. */
PRISM_API void prism_set_post_effect(prism_context *ctx, const char *name,
                                     float strength);
/** Custom effect hook (advanced): `source` must define
 *  `vec4 prism_effect(vec4 color, vec2 screen_pos);`  OpenGL compiles it at
 *  pipeline setup.  Pass NULL to clear. */
PRISM_API void prism_set_custom_effect_glsl(prism_context *ctx, const char *source);
/** Direct3D 11 custom hook: HLSL defining
 *  `float4 prism_effect(float4 color, float2 screen_pos);`  Shares the same
 *  slot as the GLSL hook — set the one matching the active backend. */
PRISM_API void prism_set_custom_effect_hlsl(prism_context *ctx, const char *source);
/** Vulkan custom hook: precompiled SPIR-V for the fragment stage (see
 *  docs/design.md for the interface contract).  word_bytes = byte size. */
PRISM_API void prism_set_custom_effect_spirv(prism_context *ctx, const void *words,
                                             size_t word_bytes);

/** Rectangle of the last submitted item (valid after any widget call). */
PRISM_API prism_rect prism_get_item_rect(const prism_context *ctx);
PRISM_API int32_t prism_is_item_hovered(const prism_context *ctx);
PRISM_API int32_t prism_is_item_active(const prism_context *ctx);

/* ------------------------------------------------------------------ */
/* Rendering                                                           */
/* ------------------------------------------------------------------ */

/** Backend-neutral geometry of the last ended frame. */
PRISM_API void prism_get_draw_data(prism_context *ctx, prism_draw_data *out_data);

/**
 * Renders the current frame with the built-in CPU backend into an RGBA8
 * buffer (straight alpha, 4 bytes/pixel unless `stride` says otherwise).
 */
PRISM_API prism_status prism_render_software(prism_context *ctx, uint8_t *rgba,
                                             uint32_t width, uint32_t height,
                                             uint32_t stride);

/**
 * Minimal dependency-free PNG writer (RGBA8) for tooling, tests and
 * bindings; writes `path` and returns PRISM_OK on success.
 */
PRISM_API prism_status prism_write_png(const char *path, const uint8_t *rgba,
                                       uint32_t width, uint32_t height,
                                       uint32_t stride);

/* ------------------------------------------------------------------ */
/* Retained-mode API                                                   */
/* ------------------------------------------------------------------ */

/**
 * Retained widgets are heap objects arranged in layouts, closer to Qt /
 * PySide.  They share the engine's styling, text and event infrastructure
 * with the immediate-mode API.
 *
 * Ownership: once a widget is added to a layout and a layout is set on a
 * window, the window owns the whole tree and prism_window_destroy() frees
 * it.  Unattached objects must be freed with prism_*_destroy().
 */
typedef struct prism_window prism_window; /**< retained top-level window */
typedef struct prism_layout prism_layout;
typedef struct prism_widget prism_widget;

typedef void (*prism_widget_callback)(prism_widget *widget, void *user_data);

PRISM_API prism_window *prism_window_create(const char *title, float width, float height);
PRISM_API void prism_window_destroy(prism_window *window);
/** Sets the root layout; the window takes ownership. */
PRISM_API prism_status prism_window_set_layout(prism_window *window, prism_layout *layout);

PRISM_API prism_layout *prism_vlayout_create(void); /**< vertical stack */
PRISM_API prism_layout *prism_hlayout_create(void); /**< horizontal stack */
PRISM_API void prism_layout_destroy(prism_layout *layout);
/** Adds a child widget; the layout takes ownership. */
PRISM_API prism_status prism_layout_add(prism_layout *layout, prism_widget *child);
/** Layout padding / gap in logical pixels (defaults from theme). */
PRISM_API void prism_layout_set_padding(prism_layout *layout, float padding);
PRISM_API void prism_layout_set_spacing(prism_layout *layout, float spacing);

PRISM_API prism_widget *prism_label_create(const char *text);
PRISM_API prism_widget *prism_button_create(const char *label);
PRISM_API prism_widget *prism_checkbox_create(const char *label, int32_t initial_value);
PRISM_API prism_widget *prism_slider_float_create(const char *label, float initial_value,
                                                  float v_min, float v_max);
PRISM_API void prism_widget_destroy(prism_widget *widget);
PRISM_API void prism_widget_set_callback(prism_widget *widget,
                                         prism_widget_callback callback, void *user_data);

PRISM_API void prism_checkbox_set_value(prism_widget *widget, int32_t value);
PRISM_API int32_t prism_checkbox_get_value(const prism_widget *widget);
PRISM_API void prism_slider_set_value(prism_widget *widget, float value);
PRISM_API float prism_slider_get_value(const prism_widget *widget);
/** Layout rect of a widget after prism_window_layout() (hit-testing, tools). */
PRISM_API prism_rect prism_widget_get_rect(const prism_widget *widget);

/** Forwards a platform event to the window's event dispatch. */
PRISM_API void prism_window_handle_event(prism_window *window, const prism_event *event);
/** Recomputes layout (call after tree/size changes). */
PRISM_API prism_status prism_window_layout(prism_window *window);
/** Paints the window and its widgets into internal draw data. */
PRISM_API prism_status prism_window_paint(prism_window *window);
/** Draw data of the last prism_window_paint(). */
PRISM_API void prism_window_get_draw_data(prism_window *window, prism_draw_data *out_data);
/** Convenience: layout + paint + CPU render into an RGBA8 buffer. */
PRISM_API prism_status prism_window_render_software(prism_window *window, uint8_t *rgba,
                                                    uint32_t width, uint32_t height,
                                                    uint32_t stride);

/* ------------------------------------------------------------------ */
/* Platform windows                                                    */
/* ------------------------------------------------------------------ */

/** Opaque OS window (Win32 / X11 / headless). */
typedef struct prism_platform_window prism_platform_window;

typedef struct prism_window_config {
    uint32_t struct_size; /**< set to sizeof(prism_window_config) */
    const char *title;
    uint32_t width, height;
    int32_t resizable;   /**< 1 = user-resizable */
    int32_t high_dpi;    /**< 1 = opt into per-monitor DPI awareness */
    /**
     * Backend selection: NULL or "auto" picks the native backend and falls
     * back to "headless"; explicit values: "win32", "x11", "headless".
     */
    const char *backend;
} prism_window_config;

PRISM_API prism_status prism_platform_window_create(const prism_window_config *config,
                                                    prism_platform_window **out_window);
PRISM_API void prism_platform_window_destroy(prism_platform_window *window);
PRISM_API int32_t prism_platform_window_should_close(const prism_platform_window *window);
PRISM_API void prism_platform_window_request_close(prism_platform_window *window);
/**
 * Drains pending OS events into `out_events` (converted to prism_event) and
 * returns the number written.  Non-blocking.
 */
PRISM_API uint32_t prism_platform_window_poll_events(prism_platform_window *window,
                                                     prism_event *out_events,
                                                     uint32_t max_events);
/** Presents an RGBA8 frame (software path: blit / XImage / DIB). */
PRISM_API prism_status prism_platform_window_present(prism_platform_window *window,
                                                     const uint8_t *rgba, uint32_t width,
                                                     uint32_t height, uint32_t stride);
PRISM_API void prism_platform_window_get_size(const prism_platform_window *window,
                                              float *out_width, float *out_height);
/** Name of the active backend ("win32", "x11", "headless"). */
PRISM_API const char *prism_platform_window_backend(const prism_platform_window *window);
/** Pushes a synthetic event into a "headless" window's event queue (tests,
 *  tooling, remote-control).  Returns PRISM_ERR_UNSUPPORTED otherwise. */
PRISM_API prism_status prism_platform_window_push_event(prism_platform_window *window,
                                                        const prism_event *event);

/* ------------------------------------------------------------------ */
/* GPU rendering devices                                               */
/* ------------------------------------------------------------------ */

/** Opaque GPU rendering device (OpenGL 3.3 / Vulkan 1.1). */
typedef struct prism_gpu_device prism_gpu_device;

typedef enum prism_gpu_api {
    PRISM_GPU_API_AUTO = 0,   /**< Platform chain (Windows: DX11 -> Vulkan -> OpenGL) */
    PRISM_GPU_API_OPENGL = 1,
    PRISM_GPU_API_VULKAN = 2,
    PRISM_GPU_API_DIRECTX11 = 3 /**< Windows-only */
} prism_gpu_api;

/**
 * Creates a GPU device for an OS window.  Returns NULL when the requested
 * API (or, for AUTO, every GPU API) is unavailable — callers fall back to
 * prism_render_software().  `width`/`height` are the target pixel size.
 */
PRISM_API prism_gpu_device *prism_gpu_device_create(prism_platform_window *window,
                                                    prism_gpu_api api, uint32_t width,
                                                    uint32_t height);
PRISM_API void prism_gpu_device_destroy(prism_gpu_device *device);
/** Name of the active backend: "opengl" or "vulkan". */
PRISM_API const char *prism_gpu_device_backend(const prism_gpu_device *device);
PRISM_API prism_status prism_gpu_device_resize(prism_gpu_device *device, uint32_t width,
                                               uint32_t height);
/**
 * Renders the context's current display list (end_frame'd or not) into the
 * device backbuffer using the context's font atlas and window background.
 */
PRISM_API prism_status prism_gpu_device_render(prism_gpu_device *device,
                                               prism_context *ctx);
/** Presents the rendered backbuffer to the window. */
PRISM_API prism_status prism_gpu_device_present(prism_gpu_device *device);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* PRISMGUI_PRISMGUI_H */
