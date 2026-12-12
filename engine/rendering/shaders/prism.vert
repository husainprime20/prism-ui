// prism.vert — PRISMGUI GPU vertex shader (Vulkan GLSL 450).
// Push constants carry the logical->clip transform.
#version 450
layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;
layout(location = 0) out vec2 v_uv;
layout(location = 1) out vec4 v_color;
layout(push_constant) uniform Push {
    vec2 scale;
    vec2 translate;
} pc;
void main() {
    v_uv = a_uv;
    // Vertex colors are packed 0xRRGGBBAA (Color::to_u32); both backends
    // deliver the raw bytes as (a,b,g,r), so swizzle back here.
    v_color = a_color.wzyx;
    gl_Position = vec4(a_pos * pc.scale + pc.translate, 0.0, 1.0);
}
