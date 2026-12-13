// engine/rendering/draw_list.cpp
#include "engine/rendering/draw_list.h"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstring>

#include "engine/rendering/font.h"

namespace prism::r {
namespace {

constexpr float kPi = 3.14159265358979323846f;

// Tessellates a rounded rect into a convex-ish polygon (arc corners).
// `segments` >= 2 forces a fixed per-corner arc resolution — used for stroke
// rings where outer and inner paths must be point-aligned; when negative the
// resolution is derived from the rounding radius.
void tessellate_rounded_rect(const Rect& rect, float rounding, std::vector<Vec2>& out,
                             int segments = -1) {
    out.clear();
    float r = clamp(rounding, 0.0f, std::min(rect.width, rect.height) * 0.5f);
    if (segments < 2) {
        if (r <= 0.5f) {
            out.push_back({rect.x, rect.y});
            out.push_back({rect.x + rect.width, rect.y});
            out.push_back({rect.x + rect.width, rect.y + rect.height});
            out.push_back({rect.x, rect.y + rect.height});
            return;
        }
        segments = std::max(2, int(r * 0.75f) + 2);
    }
    struct Corner {
        Vec2 center;
        float a0, a1;
    };
    const float x0 = rect.x, y0 = rect.y, x1 = rect.x + rect.width, y1 = rect.y + rect.height;
    const Corner corners[4] = {
        {{x0 + r, y0 + r}, kPi, kPi * 1.5f},        // top-left
        {{x1 - r, y0 + r}, kPi * 1.5f, kPi * 2.0f}, // top-right
        {{x1 - r, y1 - r}, 0.0f, kPi * 0.5f},       // bottom-right
        {{x0 + r, y1 - r}, kPi * 0.5f, kPi},        // bottom-left
    };
    out.reserve(size_t(segments) * 4 + 4);
    for (const Corner& c : corners) {
        for (int i = 0; i <= segments; ++i) {
            const float t = float(i) / float(segments);
            const float a = lerp(c.a0, c.a1, t);
            out.push_back({c.center.x + std::cos(a) * r, c.center.y + std::sin(a) * r});
        }
    }
}

} // namespace

void DrawList::reset(const Rect& clip_rect) {
    vertices.clear();
    indices.clear();
    commands.clear();
    clip_stack_.clear();
    clip_stack_.push_back(clip_rect);
    current_texture_ = UINT32_MAX;
}

void DrawList::push_clip_rect(const Rect& clip_rect) {
    const Rect merged = clip_stack_.back().intersect(clip_rect);
    clip_stack_.push_back(merged);
    current_texture_ = UINT32_MAX; // force a new command
}

void DrawList::pop_clip_rect() {
    assert(clip_stack_.size() > 1);
    if (clip_stack_.size() > 1) {
        clip_stack_.pop_back();
    }
    current_texture_ = UINT32_MAX;
}

void DrawList::ensure_command(uint32_t texture_id) {
    const Rect& clip = clip_stack_.back();
    if (!commands.empty() && current_texture_ == texture_id &&
        commands.back().clip_rect.x == clip.x && commands.back().clip_rect.y == clip.y &&
        commands.back().clip_rect.width == clip.width &&
        commands.back().clip_rect.height == clip.height) {
        return;
    }
    if (clip.empty()) {
        // Geometry inside a degenerate clip still must not leak: emit into a
        // dedicated command whose rasterization is skipped by backends.
        current_texture_ = UINT32_MAX;
    }
    DrawCmd cmd;
    cmd.clip_rect = clip;
    cmd.index_offset = uint32_t(indices.size());
    cmd.index_count = 0;
    cmd.texture_id = texture_id;
    commands.push_back(cmd);
    current_texture_ = texture_id;
}

void DrawList::push_quad(float x0, float y0, float x1, float y1, float u0, float v0,
                         float u1, float v1, uint32_t rgba, uint32_t texture_id) {
    if (clip_stack_.back().empty()) {
        return;
    }
    if (vertices.size() + 4 > 65535u) {
        assert(false && "draw list vertex budget exceeded (65535)");
        return;
    }
    ensure_command(texture_id);
    const uint16_t base = uint16_t(vertices.size());
    vertices.push_back({x0, y0, u0, v0, rgba});
    vertices.push_back({x1, y0, u1, v0, rgba});
    vertices.push_back({x1, y1, u1, v1, rgba});
    vertices.push_back({x0, y1, u0, v1, rgba});
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 0);
    indices.push_back(base + 2);
    indices.push_back(base + 3);
    commands.back().index_count += 6;
}

void DrawList::add_quad_uv(const Rect& rect, Vec2 uv0, Vec2 uv1, uint32_t rgba,
                           uint32_t texture_id) {
    push_quad(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height, uv0.x, uv0.y,
              uv1.x, uv1.y, rgba, texture_id);
}

void DrawList::add_poly_filled(const Vec2* points, size_t count, uint32_t rgba) {
    if (count < 3 || clip_stack_.back().empty()) {
        return;
    }
    if (vertices.size() + count > 65535u) {
        assert(false && "draw list vertex budget exceeded (65535)");
        return;
    }
    ensure_command(kTextureIdSolid);
    const uint16_t base = uint16_t(vertices.size());
    for (size_t i = 0; i < count; ++i) {
        vertices.push_back({points[i].x, points[i].y, 0.0f, 0.0f, rgba});
    }
    for (size_t i = 2; i < count; ++i) {
        indices.push_back(base);
        indices.push_back(base + uint16_t(i - 1));
        indices.push_back(base + uint16_t(i));
        commands.back().index_count += 3;
    }
}

void DrawList::add_glass_panel(const Rect& rect, Color fill, float rounding,
                               float blur) {
    if (rect.empty() || fill.a <= 0.0f || clip_stack_.back().empty()) {
        return;
    }
    ensure_command(kTextureIdGlass);
    const uint32_t rgba = fill.to_u32();
    auto push_v = [&](float x, float y) {
        if (vertices.size() >= 65535u) {
            return;
        }
        vertices.push_back({x, y, blur, 0.0f, rgba}); // u carries the blur radius
    };
    if (rounding <= 0.5f) {
        const uint16_t base = uint16_t(vertices.size());
        push_v(rect.x, rect.y);
        push_v(rect.x + rect.width, rect.y);
        push_v(rect.x + rect.width, rect.y + rect.height);
        push_v(rect.x, rect.y + rect.height);
        indices.push_back(base + 0);
        indices.push_back(base + 1);
        indices.push_back(base + 2);
        indices.push_back(base + 0);
        indices.push_back(base + 2);
        indices.push_back(base + 3);
        commands.back().index_count += 6;
        return;
    }
    std::vector<Vec2> pts;
    tessellate_rounded_rect(rect, rounding, pts);
    const uint16_t base = uint16_t(vertices.size());
    for (const Vec2& p : pts) {
        push_v(p.x, p.y);
    }
    for (size_t i = 2; i < pts.size(); ++i) {
        indices.push_back(base);
        indices.push_back(base + uint16_t(i - 1));
        indices.push_back(base + uint16_t(i));
        commands.back().index_count += 3;
    }
}

void DrawList::add_rect_filled(const Rect& rect, Color color, float rounding) {
    if (rect.empty() || color.a <= 0.0f) {
        return;
    }
    if (rounding <= 0.5f) {
        const uint32_t rgba = color.to_u32();
        push_quad(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height, 0, 0, 0, 0,
                  rgba, kTextureIdSolid);
        return;
    }
    std::vector<Vec2> pts;
    tessellate_rounded_rect(rect, rounding, pts);
    add_poly_filled(pts.data(), pts.size(), color.to_u32());
}

void DrawList::add_poly_filled_vcol(const Vec2* points, const uint32_t* colors, size_t count) {
    if (count < 3 || clip_stack_.back().empty()) {
        return;
    }
    if (vertices.size() + count > 65535u) {
        assert(false && "draw list vertex budget exceeded (65535)");
        return;
    }
    ensure_command(kTextureIdSolid);
    const uint16_t base = uint16_t(vertices.size());
    for (size_t i = 0; i < count; ++i) {
        vertices.push_back({points[i].x, points[i].y, 0.0f, 0.0f, colors[i]});
    }
    for (size_t i = 2; i < count; ++i) {
        indices.push_back(base);
        indices.push_back(base + uint16_t(i - 1));
        indices.push_back(base + uint16_t(i));
        commands.back().index_count += 3;
    }
}

void DrawList::add_rect_filled_gradient(const Rect& rect, Color top, Color bottom,
                                        float rounding) {
    if (rect.empty() || (top.a <= 0.0f && bottom.a <= 0.0f)) {
        return;
    }
    auto lerp_c = [](Color a, Color b, float t) {
        return Color{a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t,
                     a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
    };
    const float inv_h = rect.height > 0.0f ? 1.0f / rect.height : 0.0f;
    if (rounding <= 0.5f) {
        const Vec2 pts[4] = {{rect.x, rect.y},
                             {rect.x + rect.width, rect.y},
                             {rect.x + rect.width, rect.y + rect.height},
                             {rect.x, rect.y + rect.height}};
        const uint32_t cols[4] = {top.to_u32(), top.to_u32(), bottom.to_u32(),
                                  bottom.to_u32()};
        add_poly_filled_vcol(pts, cols, 4);
        return;
    }
    std::vector<Vec2> pts;
    tessellate_rounded_rect(rect, rounding, pts);
    std::vector<uint32_t> cols(pts.size());
    for (size_t i = 0; i < pts.size(); ++i) {
        const float t = clamp((pts[i].y - rect.y) * inv_h, 0.0f, 1.0f);
        cols[i] = lerp_c(top, bottom, t).to_u32();
    }
    add_poly_filled_vcol(pts.data(), cols.data(), pts.size());
}

void DrawList::add_rect(const Rect& rect, Color color, float rounding, float thickness) {
    if (rect.empty() || color.a <= 0.0f) {
        return;
    }
    // Stroke as four side quads; rounded corners are approximated by the
    // convex fill of the outer path minus inner path via two polygon rings
    // is overkill for UI borders — use per-side quads plus corner arcs.
    const float t = thickness;
    const uint32_t rgba = color.to_u32();
    const float x0 = rect.x, y0 = rect.y, x1 = rect.x + rect.width, y1 = rect.y + rect.height;
    if (rounding <= 0.5f) {
        push_quad(x0, y0, x1, y0 + t, 0, 0, 0, 0, rgba, kTextureIdSolid);              // top
        push_quad(x0, y1 - t, x1, y1, 0, 0, 0, 0, rgba, kTextureIdSolid);              // bottom
        push_quad(x0, y0 + t, x0 + t, y1 - t, 0, 0, 0, 0, rgba, kTextureIdSolid);      // left
        push_quad(x1 - t, y0 + t, x1, y1 - t, 0, 0, 0, 0, rgba, kTextureIdSolid);      // right
        return;
    }
    // Rounded stroke: outer rounded rect minus inner rounded rect rendered as
    // a triangle strip between two tessellated rings.  Both rings use the
    // same per-corner arc resolution so their points stay aligned.
    std::vector<Vec2> outer, inner;
    const float r_outer = clamp(rounding, 0.0f, std::min(rect.width, rect.height) * 0.5f);
    const int segments = std::max(2, int(r_outer * 0.75f) + 2);
    tessellate_rounded_rect(rect, rounding, outer, segments);
    tessellate_rounded_rect(rect.expand(-t), std::max(rounding - t, 0.0f), inner, segments);
    const size_t n = std::min(outer.size(), inner.size());
    if (n < 3) {
        return;
    }
    if (vertices.size() + n * 2 > 65535u) {
        return;
    }
    ensure_command(kTextureIdSolid);
    const uint16_t base = uint16_t(vertices.size());
    for (size_t i = 0; i < n; ++i) {
        vertices.push_back({outer[i].x, outer[i].y, 0, 0, rgba});
        vertices.push_back({inner[i].x, inner[i].y, 0, 0, rgba});
    }
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i + 1) % n;
        indices.push_back(base + uint16_t(i * 2));
        indices.push_back(base + uint16_t(j * 2));
        indices.push_back(base + uint16_t(j * 2 + 1));
        indices.push_back(base + uint16_t(i * 2));
        indices.push_back(base + uint16_t(j * 2 + 1));
        indices.push_back(base + uint16_t(i * 2 + 1));
        commands.back().index_count += 6;
    }
}

void DrawList::add_line(Vec2 a, Vec2 b, Color color, float thickness) {
    Vec2 d = b - a;
    const float len = d.length();
    if (len < 0.01f) {
        return;
    }
    const Vec2 n = Vec2(-d.y / len, d.x / len) * (thickness * 0.5f);
    const uint32_t rgba = color.to_u32();
    if (vertices.size() + 4 > 65535u) {
        return;
    }
    ensure_command(kTextureIdSolid);
    const uint16_t base = uint16_t(vertices.size());
    vertices.push_back({a.x + n.x, a.y + n.y, 0, 0, rgba});
    vertices.push_back({b.x + n.x, b.y + n.y, 0, 0, rgba});
    vertices.push_back({b.x - n.x, b.y - n.y, 0, 0, rgba});
    vertices.push_back({a.x - n.x, a.y - n.y, 0, 0, rgba});
    indices.push_back(base + 0);
    indices.push_back(base + 1);
    indices.push_back(base + 2);
    indices.push_back(base + 0);
    indices.push_back(base + 2);
    indices.push_back(base + 3);
    commands.back().index_count += 6;
}

void DrawList::add_convex_poly(const Vec2* points, size_t count, Color color) {
    add_poly_filled(points, count, color.to_u32());
}

void DrawList::add_circle_filled(Vec2 center, float radius, Color color, int segments) {
    if (radius <= 0.0f || segments < 3) {
        return;
    }
    std::vector<Vec2> pts(static_cast<size_t>(segments), Vec2{});
    for (int i = 0; i < segments; ++i) {
        const float a = 2.0f * kPi * float(i) / float(segments);
        pts[size_t(i)] = {center.x + std::cos(a) * radius, center.y + std::sin(a) * radius};
    }
    add_poly_filled(pts.data(), pts.size(), color.to_u32());
}

void DrawList::add_image(const Rect& rect, Vec2 uv0, Vec2 uv1, Color color,
                         uint32_t texture_id) {
    push_quad(rect.x, rect.y, rect.x + rect.width, rect.y + rect.height, uv0.x, uv0.y,
              uv1.x, uv1.y, color.to_u32(), texture_id);
}

namespace {

// Arc parameterization for gauges: 0 rad = 12 o'clock, positive = clockwise.
inline Vec2 arc_point(Vec2 center, float radius, float angle) {
    const float a = angle - kPi * 0.5f;
    return {center.x + std::cos(a) * radius, center.y + std::sin(a) * radius};
}

} // namespace

void DrawList::add_circle(Vec2 center, float radius, Color color, int segments,
                          float thickness) {
    add_arc(center, radius, 0.0f, 2.0f * kPi, color, segments, thickness);
}

void DrawList::add_arc(Vec2 center, float radius, float angle_min, float angle_max,
                       Color color, int segments, float thickness) {
    if (radius <= 0.5f || color.a <= 0.0f || angle_max - angle_min < 0.001f) {
        return;
    }
    if (segments < 3) {
        segments = 3;
    }
    const float sweep = angle_max - angle_min;
    const int steps = std::max(1, int(sweep / (2.0f * kPi) * float(segments)));
    const float half = thickness * 0.5f;
    const uint32_t rgba = color.to_u32();
    if (vertices.size() + size_t(steps + 1) * 4 > 65535u) {
        return;
    }
    ensure_command(kTextureIdSolid);
    const uint16_t base = uint16_t(vertices.size());
    for (int i = 0; i <= steps; ++i) {
        const float t = float(i) / float(steps);
        const Vec2 p = arc_point(center, radius, angle_min + sweep * t);
        const Vec2 outer = {p.x + (p.x - center.x) / radius * half,
                            p.y + (p.y - center.y) / radius * half};
        const Vec2 inner = {p.x - (p.x - center.x) / radius * half,
                            p.y - (p.y - center.y) / radius * half};
        vertices.push_back({outer.x, outer.y, 0, 0, rgba});
        vertices.push_back({inner.x, inner.y, 0, 0, rgba});
    }
    for (int i = 0; i < steps; ++i) {
        const uint16_t v0 = uint16_t(base + i * 2);
        indices.push_back(v0);
        indices.push_back(uint16_t(v0 + 1));
        indices.push_back(uint16_t(v0 + 2));
        indices.push_back(v0);
        indices.push_back(uint16_t(v0 + 2));
        indices.push_back(uint16_t(v0 + 3));
        commands.back().index_count += 6;
    }
}

void DrawList::add_triangle_filled(Vec2 a, Vec2 b, Vec2 c, Color color) {
    const Vec2 pts[3] = {a, b, c};
    add_poly_filled(pts, 3, color.to_u32());
}

void DrawList::add_text(const Font& font, Vec2 pos, Color color, const char* text,
                        const char* text_end, float letter_spacing, float scale) {
    if (!text || color.a <= 0.0f) {
        return;
    }
    if (!text_end) {
        text_end = text + std::strlen(text);
    }
    const float s = scale > 0.0f ? scale : 1.0f;
    if (letter_spacing <= 0.0f) {
        font.draw(*this, pos, color.to_u32(), text, text_end, s);
        return;
    }
    // Tracked text: draw glyph by glyph, adding the tracking after each.
    float x = pos.x;
    const char* p = text;
    char glyph[5];
    while (p < text_end) {
        uint32_t cp = 0;
        int len = 1;
        const unsigned char c0 = (unsigned char)*p;
        if (c0 < 0x80) {
            cp = c0;
        } else if ((c0 >> 5) == 0x6 && p + 1 < text_end) {
            cp = ((c0 & 0x1Fu) << 6) | ((unsigned char)p[1] & 0x3Fu);
            len = 2;
        } else if ((c0 >> 4) == 0xE && p + 2 < text_end) {
            cp = ((c0 & 0x0Fu) << 12) | (((unsigned char)p[1] & 0x3Fu) << 6) |
                 ((unsigned char)p[2] & 0x3Fu);
            len = 3;
        } else if ((c0 >> 3) == 0x1E && p + 3 < text_end) {
            cp = ((c0 & 0x07u) << 18) | (((unsigned char)p[1] & 0x3Fu) << 12) |
                 (((unsigned char)p[2] & 0x3Fu) << 6) | ((unsigned char)p[3] & 0x3Fu);
            len = 4;
        }
        std::memcpy(glyph, p, size_t(len));
        glyph[len] = '\0';
        font.draw(*this, {x, pos.y}, color.to_u32(), glyph, glyph + len, s);
        x += font.codepoint_advance(cp) * s + letter_spacing * s;
        p += len;
    }
}

void DrawList::append(const DrawList& other) {
    if (other.indices.empty()) {
        return;
    }
    if (vertices.size() + other.vertices.size() > 65535u) {
        return;
    }
    const uint16_t base = uint16_t(vertices.size());
    const size_t index_base = indices.size();
    vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
    indices.reserve(indices.size() + other.indices.size());
    for (uint16_t idx : other.indices) {
        indices.push_back(uint16_t(idx + base));
    }
    for (const DrawCmd& cmd : other.commands) {
        if (cmd.index_count == 0) {
            continue;
        }
        DrawCmd merged = cmd;
        merged.index_offset = uint32_t(index_base + cmd.index_offset);
        commands.push_back(merged);
    }
}

} // namespace prism::r
