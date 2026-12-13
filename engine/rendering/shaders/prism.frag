// prism.frag — PRISMGUI GPU fragment shader (Vulkan GLSL 450).
// Push constants carry the post-effect parameters (offset 16+).
#version 450
layout(location = 0) in vec2 v_uv;
layout(location = 1) in vec4 v_color;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_tex;
layout(push_constant) uniform PushF {
    layout(offset = 16) vec4 effect;     // x: id, y: strength, z: time
    layout(offset = 32) vec4 resolution; // w, h
} pcf;
// PRISM_CUSTOM_EFFECT_BEGIN
// Screen-space post effect (keep in sync with the software backend and
// gpu_gl.cpp's kFragSrc).
vec4 prism_effect(vec4 color, vec2 screen_pos) {
    float id = pcf.effect.x;
    float strength = pcf.effect.y;
    if (id == 1.0 || id == 4.0) { // scanlines
        float s = 0.88 + 0.12 * sin(screen_pos.y * 3.14159);
        color.rgb *= mix(1.0, s, strength);
    }
    if (id == 2.0 || id == 4.0) { // vignette
        float d = distance(screen_pos / pcf.resolution.xy, vec2(0.5));
        color.rgb *= mix(1.0, smoothstep(0.9, 0.35, d), strength);
    }
    if (id == 3.0 || id == 4.0) { // noise
        float n = fract(sin(dot(screen_pos + pcf.effect.z * 61.0,
                                vec2(12.9898, 78.233))) * 43758.5453);
        color.rgb += (n - 0.5) * 0.22 * strength;
    }
    return color;
}
// PRISM_CUSTOM_EFFECT_END
void main() {
    o_color = prism_effect(v_color * texture(u_tex, v_uv), gl_FragCoord.xy);
}
