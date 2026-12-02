#version 450

// SDL_gpu NDC is y-up; input positions and scissors are drawable pixels, y-down.
// Decode authored sRGB to linear light before the attachment blends it.

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec4 a_color;

layout(set = 1, binding = 0, std140) uniform Screen {
    vec4 transform;
    vec4 u_output; // x: linear-light scale (SDR white / 80 nits in HDR)
} screen;

layout(location = 0) flat out vec4 v_color;

// sRGB EOTF (IEC 61966-2-1), exact — not the 2.2 power approximation.
vec3 srgbToLinear(vec3 s) {
    return mix(s / 12.92, pow((s + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), s));
}

void main() {
    // Alpha is a coverage/opacity fraction, never gamma-encoded: it stays as is.
    v_color = vec4(srgbToLinear(a_color.rgb) * screen.u_output.x, a_color.a);
    gl_Position = vec4(a_pos * screen.transform.xy + screen.transform.zw, 0.0, 1.0);
}
