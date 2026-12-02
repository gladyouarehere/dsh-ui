#version 450

layout(location = 0) in vec2 a_pos;
layout(location = 1) in vec2 a_uv;
layout(location = 2) in vec4 a_color;

layout(set = 1, binding = 0, std140) uniform Screen {
    vec4 transform;
    vec4 u_output; // x: linear-light scale, applied through the tint
} screen;

layout(location = 0) out vec2 v_uv;
layout(location = 1) flat out vec4 v_color;

vec3 srgbToLinear(vec3 s) {
    return mix(s / 12.92, pow((s + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), s));
}

void main() {
    v_uv = a_uv;
    v_color = vec4(srgbToLinear(a_color.rgb) * screen.u_output.x, a_color.a);
    gl_Position = vec4(a_pos * screen.transform.xy + screen.transform.zw, 0.0, 1.0);
}
