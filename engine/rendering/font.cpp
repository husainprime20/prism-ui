// engine/rendering/font.cpp
#include "engine/rendering/font.h"

#include <cstdio>
#include <cstring>

#include "engine/core/log.h"
#include "engine/rendering/draw_list.h"

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace prism::r {

// The generated translation unit (cmake/embed_file.cmake) provides the bytes.
extern "C" {
extern const unsigned char prism_default_font_ttf[];
extern const unsigned int prism_default_font_ttf_size;
}

const void* default_font_ttf(size_t* out_size) {
    if (out_size) {
        *out_size = prism_default_font_ttf_size;
    }
    return prism_default_font_ttf;
}

namespace {

struct Glyph {
    stbtt_packedchar packed;
    bool present = false;
};

constexpr int kAtlasPadding = 1;
// Codepoint ranges packed into the atlas: printable ASCII + Latin-1.
constexpr int kRangeCount = 2;

} // namespace

struct Font::Impl {
    std::vector<uint8_t> ttf;      // keep TTF bytes alive for stbtt
    stbtt_fontinfo info{};
    std::vector<Glyph> glyphs;     // indexed by codepoint (sparse, capped)
    stbtt_pack_range ranges[kRangeCount]{};
    std::vector<stbtt_packedchar> ascii_chars;
    std::vector<stbtt_packedchar> latin1_chars;
    float scale = 1.0f;

    const stbtt_packedchar* glyph(uint32_t cp) const {
        if (cp >= 0x20 && cp < 0x7F) {
            return &ascii_chars[size_t(cp - 0x20)];
        }
        if (cp >= 0xA0 && cp < 0x100) {
            return &latin1_chars[size_t(cp - 0xA0)];
        }
        return nullptr;
    }
};

uint32_t utf8_next(const char** cursor, const char* end) {
    const char* p = *cursor;
    if (p >= end || *p == '\0') {
        return 0;
    }
    const uint8_t c = uint8_t(*p);
    uint32_t cp = 0;
    int extra = 0;
    if (c < 0x80) {
        cp = c;
        extra = 0;
    } else if ((c & 0xE0) == 0xC0) {
        cp = c & 0x1Fu;
        extra = 1;
    } else if ((c & 0xF0) == 0xE0) {
        cp = c & 0x0Fu;
        extra = 2;
    } else if ((c & 0xF8) == 0xF0) {
        cp = c & 0x07u;
        extra = 3;
    } else {
        *cursor = p + 1;
        return 0xFFFD;
    }
    if (extra > 0 && (p + extra >= end)) {
        *cursor = end;
        return 0xFFFD;
    }
    for (int i = 0; i < extra; ++i) {
        const uint8_t cc = uint8_t(p[1 + i]);
        if ((cc & 0xC0) != 0x80) {
            *cursor = p + 1 + i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (cc & 0x3Fu);
    }
    *cursor = p + 1 + extra;
    return cp;
}

Font::Font() : impl_(std::make_unique<Impl>()) {}
Font::~Font() = default;

bool Font::load_from_memory(const void* ttf_data, size_t size, float pixel_height,
                            float raster_scale) {
    valid_ = false;
    if (!ttf_data || size < 16 || pixel_height <= 0.0f || raster_scale <= 0.0f) {
        return false;
    }
    Impl& im = *impl_;
    im.ttf.assign(static_cast<const uint8_t*>(ttf_data),
                  static_cast<const uint8_t*>(ttf_data) + size);
    const int offset = stbtt_GetFontOffsetForIndex(im.ttf.data(), 0);
    if (offset < 0 || !stbtt_InitFont(&im.info, im.ttf.data(), offset)) {
        PRISM_LOG_ERROR("font: failed to parse TrueType font");
        return false;
    }
    // Atlas glyphs are packed at the device size; metrics stay logical.
    const float pack_height = pixel_height * raster_scale;
    im.scale = stbtt_ScaleForPixelHeight(&im.info, pack_height) / raster_scale;

    int ascent = 0, descent = 0, line_gap = 0;
    stbtt_GetFontVMetrics(&im.info, &ascent, &descent, &line_gap);
    pixel_height_ = pixel_height;
    raster_scale_ = raster_scale;
    ascent_ = float(ascent) * im.scale;
    descent_ = float(-descent) * im.scale;
    line_gap_ = float(line_gap) * im.scale;

    // Pack ASCII 0x20..0x7E and Latin-1 0xA0..0xFF.
    im.ascii_chars.assign(0x7F - 0x20, stbtt_packedchar{});
    im.latin1_chars.assign(0x100 - 0xA0, stbtt_packedchar{});
    im.ranges[0] = {};
    im.ranges[0].font_size = pack_height;
    im.ranges[0].first_unicode_codepoint_in_range = 0x20;
    im.ranges[0].num_chars = int(im.ascii_chars.size());
    im.ranges[0].chardata_for_range = im.ascii_chars.data();
    im.ranges[1] = {};
    im.ranges[1].font_size = pack_height;
    im.ranges[1].first_unicode_codepoint_in_range = 0xA0;
    im.ranges[1].num_chars = int(im.latin1_chars.size());
    im.ranges[1].chardata_for_range = im.latin1_chars.data();

    for (int attempt = 0; attempt < 2; ++attempt) {
        const int dim = attempt == 0 ? 512 : 1024;
        std::vector<uint8_t> coverage(size_t(dim) * size_t(dim), 0);
        stbtt_pack_context spc{};
        if (!stbtt_PackBegin(&spc, coverage.data(), dim, dim, 0, kAtlasPadding, nullptr)) {
            continue;
        }
        stbtt_PackSetOversampling(&spc, 1, 1);
        const int ok = stbtt_PackFontRanges(&spc, im.ttf.data(), 0, im.ranges, kRangeCount);
        stbtt_PackEnd(&spc);
        if (!ok) {
            continue;
        }
        // Convert A8 coverage to RGBA8 (white + alpha) for generic sampling.
        atlas_width_ = dim;
        atlas_height_ = dim;
        atlas_.assign(size_t(dim) * size_t(dim) * 4, 255);
        for (size_t i = 0, n = coverage.size(); i < n; ++i) {
            atlas_[i * 4 + 3] = coverage[i];
        }
        valid_ = true;
        return true;
    }
    PRISM_LOG_ERROR("font: glyph atlas packing failed");
    return false;
}

bool Font::load_from_file(const char* path, float pixel_height, float raster_scale) {
    std::FILE* f = std::fopen(path, "rb");
    if (!f) {
        return false;
    }
    std::fseek(f, 0, SEEK_END);
    const long len = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    if (len <= 0) {
        std::fclose(f);
        return false;
    }
    std::vector<uint8_t> data(static_cast<size_t>(len), 0);
    const size_t read = std::fread(data.data(), 1, data.size(), f);
    std::fclose(f);
    return read == data.size() &&
           load_from_memory(data.data(), data.size(), pixel_height, raster_scale);
}

bool Font::valid() const { return valid_; }

float Font::line_height() const { return ascent_ + descent_ + line_gap_; }
float Font::ascent() const { return ascent_; }

float Font::codepoint_advance(uint32_t codepoint) const {
    if (!valid_) {
        return 0.0f;
    }
    const Impl& im = *impl_;
    const stbtt_packedchar* ch = nullptr;
    if (codepoint >= 0x20 && codepoint < 0x7F) {
        ch = &im.ascii_chars[size_t(codepoint - 0x20)];
    } else if (codepoint >= 0xA0 && codepoint < 0x100) {
        ch = &im.latin1_chars[size_t(codepoint - 0xA0)];
    } else if (codepoint == '\t') {
        return im.ascii_chars[size_t(' ' - 0x20)].xadvance * 4.0f;
    }
    if (!ch || (ch->xadvance == 0.0f && ch->x0 == ch->x1)) {
        // Fallback: '?'.
        ch = &im.ascii_chars[size_t('?' - 0x20)];
    }
    return ch->xadvance / raster_scale_;
}

Vec2 Font::measure(const char* text, const char* text_end, float scale) const {
    if (!valid_ || !text) {
        return {};
    }
    if (!text_end) {
        text_end = text + std::strlen(text);
    }
    const float s = scale > 0.0f ? scale : 1.0f;
    float width = 0.0f;
    const char* cursor = text;
    while (cursor < text_end) {
        const uint32_t cp = utf8_next(&cursor, text_end);
        if (cp == 0) {
            break;
        }
        if (cp == '\n') {
            break; // single-line measurement
        }
        width += codepoint_advance(cp) * s;
    }
    return {width, line_height() * s};
}

void Font::draw(DrawList& list, Vec2 pos, uint32_t rgba, const char* text,
                const char* text_end, float scale) const {
    if (!valid_ || !text) {
        return;
    }
    if (!text_end) {
        text_end = text + std::strlen(text);
    }
    const float s = scale > 0.0f ? scale : 1.0f;
    const Impl& im = *impl_;
    const float inv_w = atlas_width_ > 0 ? 1.0f / float(atlas_width_) : 0.0f;
    const float inv_h = atlas_height_ > 0 ? 1.0f / float(atlas_height_) : 0.0f;
    const float inv_rs = 1.0f / raster_scale_;
    const float baseline = pos.y + ascent_ * s;
    float x = pos.x;
    const char* cursor = text;
    while (cursor < text_end) {
        const uint32_t cp = utf8_next(&cursor, text_end);
        if (cp == 0) {
            break;
        }
        if (cp == '\n') {
            break;
        }
        if (cp == '\t') {
            x += codepoint_advance(cp) * s;
            continue;
        }
        const stbtt_packedchar* ch = im.glyph(cp);
        if (!ch || (ch->x0 == ch->x1 && ch->y0 == ch->y1 && ch->xadvance == 0.0f)) {
            ch = im.glyph('?');
        }
        if (!ch) {
            continue;
        }
        stbtt_aligned_quad q{};
        float qx = x, qy = baseline;
        // Inline quad computation; packed glyph metrics are converted from
        // atlas (device) pixels back to logical units, then scaled.
        q.x0 = qx + ch->xoff * inv_rs * s;
        q.y0 = qy + ch->yoff * inv_rs * s;
        q.x1 = qx + (ch->xoff + float(ch->x1 - ch->x0)) * inv_rs * s;
        q.y1 = qy + (ch->yoff + float(ch->y1 - ch->y0)) * inv_rs * s;
        q.s0 = float(ch->x0) * inv_w;
        q.t0 = float(ch->y0) * inv_h;
        q.s1 = float(ch->x1) * inv_w;
        q.t1 = float(ch->y1) * inv_h;

        if (ch->x1 > ch->x0 && ch->y1 > ch->y0) {
            list.add_quad_uv(Rect::from_min_max({q.x0, q.y0}, {q.x1, q.y1}),
                             {q.s0, q.t0}, {q.s1, q.t1}, rgba, kTextureIdFontAtlas);
        }
        x += ch->xadvance * inv_rs * s;
    }
}

size_t Font::caret_index_at_x(const char* text, const char* text_end, float x) const {
    if (!valid_ || !text) {
        return 0;
    }
    if (!text_end) {
        text_end = text + std::strlen(text);
    }
    float cursor_x = 0.0f;
    const char* cursor = text;
    const char* best = text;
    while (cursor < text_end) {
        const char* before = cursor;
        const uint32_t cp = utf8_next(&cursor, text_end);
        if (cp == 0) {
            break;
        }
        const float adv = codepoint_advance(cp);
        if (x < cursor_x + adv * 0.5f) {
            return size_t(before - text);
        }
        cursor_x += adv;
        best = cursor;
    }
    return size_t(best - text);
}

uint32_t Font::texture_id() const { return kTextureIdFontAtlas; }

} // namespace prism::r
