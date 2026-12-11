// backends/software/rasterizer.h — reference CPU renderer for DrawList.
//
// This backend makes PRISMGUI usable and testable everywhere (headless CI,
// servers, remote displays) and doubles as the executable specification for
// GPU backends.  Quality: 4-sample rotated-grid anti-aliasing, bilinear
// texture sampling, source-over alpha blending, scissor clipping.
#pragma once

#include <cstdint>

#include "engine/rendering/draw_list.h"

namespace prism::sw {

struct RenderTarget {
    uint8_t* rgba = nullptr; // straight-alpha RGBA8, row-major
    int width = 0;
    int height = 0;
    int stride = 0; // bytes per row; 0 = width * 4
};

// Clears `target` to `clear_color` and rasterizes `list`.
// `atlas_rgba` is the RGBA8 font atlas for texture id 1 (may be null if the
// list has no textured geometry).  `scale` maps logical draw-list units to
// target pixels (device scale / supersampling factor); the target must be
// display_size * scale pixels.
void render(const r::DrawList& list, const uint8_t* atlas_rgba, int atlas_width,
            int atlas_height, const RenderTarget& target, Color clear_color,
            float scale = 1.0f);

} // namespace prism::sw
