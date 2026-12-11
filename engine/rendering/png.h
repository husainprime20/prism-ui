// engine/rendering/png.h — minimal dependency-free PNG writer (RGBA8).
#pragma once

#include <cstdint>

namespace prism::r {

// Writes an RGBA8 image as a PNG file (stored/uncompressed DEFLATE blocks).
// Returns true on success.
bool write_png(const char* path, const uint8_t* rgba, uint32_t width, uint32_t height,
               uint32_t stride);

} // namespace prism::r
