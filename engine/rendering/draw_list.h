// engine/rendering/draw_list.h — backend-neutral retained draw command stream.
//
// The widget layer appends vertices/indices here; a renderer backend (CPU,
// OpenGL, ...) then consumes DrawList contents.  Vertices use screen-space
// logical pixels, y-down.  Vertex colors are packed 0xRRGGBBAA.  texture_id
// 0 means "solid color" (u/v ignored); the font atlas uses texture id 1.
#pragma once

#include <cstdint>
#include <vector>

#include "engine/core/types.h"

namespace prism::r {

struct Vertex {
    float x = 0.0f, y = 0.0f;
    float u = 0.0f, v = 0.0f;
    uint32_t rgba = 0xffffffffu;
};

struct DrawCmd {
    Rect clip_rect;
    uint32_t index_offset = 0;
    uint32_t index_count = 0;
    uint32_t texture_id = 0;
};

constexpr uint32_t kTextureIdSolid = 0;
constexpr uint32_t kTextureIdFontAtlas = 1;
// Glass surface marker: GPU backends treat it as the solid/white texture
// (a translucent fill), while the software rasterizer frosts the backdrop
// behind the batch first (blur radius travels in the vertices' u channel).
constexpr uint32_t kTextureIdGlass = 2;

class Font;

class DrawList {
public:
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;
    std::vector<DrawCmd> commands;

    // --- post effect (screen-space, applied in the fragment shader) ---
    // 0 none, 1 scanlines, 2 vignette, 3 noise, 4 crt.  Strength 0..1.
    int post_effect_id = 0;
    float post_effect_strength = 1.0f;
    float post_effect_time = 0.0f;
    // Optional custom effect hook (advanced): GL accepts a GLSL function
    // `vec4 prism_effect(vec4 color, vec2 screen_pos)` source; Vulkan accepts
    // precompiled SPIR-V for the fragment stage; the software backend
    // ignores custom code.  Owned by the caller (must outlive the frame).
    const char* custom_shader = nullptr;
    const void* custom_spirv = nullptr;
    size_t custom_spirv_size = 0;

    // Clears all geometry and resets the clip stack to `clip_rect`.
    void reset(const Rect& clip_rect);
    void push_clip_rect(const Rect& clip_rect);
    void pop_clip_rect();
    const Rect& clip_rect() const { return clip_stack_.back(); }

    // Shape primitives.  `rounding` is a corner radius in pixels.
    void add_rect_filled(const Rect& rect, Color color, float rounding = 0.0f);
    // Frosted-glass surface: the software rasterizer blurs the backdrop
    // behind this rect (radius `blur`, 0 = plain translucent fill) before
    // blending `fill` on top.  GPU backends render the translucent fill.
    void add_glass_panel(const Rect& rect, Color fill, float rounding,
                         float blur);
    // Vertical two-color gradient fill (rounded via tessellation).
    void add_rect_filled_gradient(const Rect& rect, Color top, Color bottom,
                                  float rounding = 0.0f);
    // Filled convex polygon with per-vertex colors (gradient support).
    void add_poly_filled_vcol(const Vec2* points, const uint32_t* colors, size_t count);
    void add_rect(const Rect& rect, Color color, float rounding = 0.0f, float thickness = 1.0f);
    void add_line(Vec2 a, Vec2 b, Color color, float thickness = 1.0f);
    void add_convex_poly(const Vec2* points, size_t count, Color color);
    void add_circle_filled(Vec2 center, float radius, Color color, int segments = 24);
    // Stroked circle (ring).
    void add_circle(Vec2 center, float radius, Color color, int segments = 32,
                    float thickness = 1.0f);
    // Stroked arc.  Angles in radians, 0 = 12 o'clock, positive = clockwise
    // (the natural gauge convention).
    void add_arc(Vec2 center, float radius, float angle_min, float angle_max, Color color,
                 int segments = 32, float thickness = 2.0f);
    void add_triangle_filled(Vec2 a, Vec2 b, Vec2 c, Color color);
    // Textured quad (images, font glyphs).  uv in [0,1] of the texture.
    void add_image(const Rect& rect, Vec2 uv0, Vec2 uv1, Color color,
                   uint32_t texture_id = kTextureIdFontAtlas);
    // Draws UTF-8 text with the given font at `pos` (top-left of the line).
    // `letter_spacing` > 0 adds extra tracking after each glyph (tracked caps);
    // `scale` multiplies the logical size (display numerals).
    void add_text(const Font& font, Vec2 pos, Color color, const char* text,
                  const char* text_end = nullptr, float letter_spacing = 0.0f,
                  float scale = 1.0f);

    // Appends another list's geometry after ours (commands are re-based).
    void append(const DrawList& other);

    // Quad with explicit uvs — the low-level path used by text and images.
    void add_quad_uv(const Rect& rect, Vec2 uv0, Vec2 uv1, uint32_t rgba,
                     uint32_t texture_id);

    size_t vertex_count() const { return vertices.size(); }
    size_t index_count() const { return indices.size(); }

private:
    struct CmdState {
        Rect clip;
        uint32_t texture_id = kTextureIdSolid;
    };

    void ensure_command(uint32_t texture_id);
    void push_quad(float x0, float y0, float x1, float y1, float u0, float v0,
                   float u1, float v1, uint32_t rgba, uint32_t texture_id);
    void add_poly_filled(const Vec2* points, size_t count, uint32_t rgba);

    std::vector<Rect> clip_stack_;
    uint32_t current_texture_ = UINT32_MAX;
};

} // namespace prism::r
