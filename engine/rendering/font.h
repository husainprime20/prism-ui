// engine/rendering/font.h — TrueType font loading, atlas packing, text metrics.
//
// Milestone-1 text stack: stb_truetype rasterizes glyph outlines into an
// A8-coverage atlas (stored as RGBA8 with white RGB + alpha coverage).  The
// planned FreeType + HarfBuzz stack (full Unicode shaping / i18n) plugs in
// behind this interface later.
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "engine/core/types.h"

namespace prism::r {

class DrawList;

// Decodes the next UTF-8 codepoint at *cursor (NUL-safe) and advances it.
// Returns 0 at end of string; invalid bytes decode to U+FFFD.
uint32_t utf8_next(const char** cursor, const char* end);

class Font {
public:
    Font();
    ~Font();
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    // Takes ownership of a copy of the TTF bytes.  `pixel_height` is the
    // logical em size in pixels (e.g. 16).  `raster_scale` (> 0) packs the
    // atlas at pixel_height * raster_scale while all metrics and emitted
    // quads stay in logical units — this is what makes scaled/DPI rendering
    // and supersampled output keep crisp text.
    bool load_from_memory(const void* ttf_data, size_t size, float pixel_height,
                          float raster_scale = 1.0f);
    bool load_from_file(const char* path, float pixel_height, float raster_scale = 1.0f);
    bool valid() const;

    float raster_scale() const { return raster_scale_; }

    float pixel_height() const { return pixel_height_; }
    float line_height() const;
    float ascent() const;

    // Size of the rendered text in pixels (single line, top-left anchored).
    // `scale` multiplies the logical size (display numerals from one atlas —
    // crisp while scale * render_scale <= raster_scale()).
    Vec2 measure(const char* text, const char* text_end = nullptr,
                 float scale = 1.0f) const;

    // Appends glyph quads for one line of text at `pos` (top-left).
    void draw(DrawList& list, Vec2 pos, uint32_t rgba, const char* text,
              const char* text_end = nullptr, float scale = 1.0f) const;

    // Horizontal advance for a codepoint at the current size.
    float codepoint_advance(uint32_t codepoint) const;
    float line_height_scaled(float scale = 1.0f) const { return line_height() * scale; }

    // Byte offset of the caret position nearest to `x` when clicking into
    // text rendered at `pos`.  Used by text-input widgets.
    size_t caret_index_at_x(const char* text, const char* text_end, float x) const;

    uint32_t texture_id() const; // r::kTextureIdFontAtlas
    int atlas_width() const { return atlas_width_; }
    int atlas_height() const { return atlas_height_; }
    // RGBA8 atlas pixels (white RGB, coverage in alpha), row-major.
    const uint8_t* atlas_pixels() const { return atlas_.data(); }

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;

    std::vector<uint8_t> atlas_;
    int atlas_width_ = 0;
    int atlas_height_ = 0;
    float pixel_height_ = 0.0f;
    float raster_scale_ = 1.0f;
    float ascent_ = 0.0f;
    float descent_ = 0.0f;
    float line_gap_ = 0.0f;
    bool valid_ = false;
};

// The built-in default UI font (Public Sans Regular), compiled into the
// library so that a fresh install renders text with zero setup.
const void* default_font_ttf(size_t* out_size);

} // namespace prism::r
