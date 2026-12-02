#version 450
// See quad.vert for the pixel-to-NDC transform and sRGB decoding.
layout(location=0) in vec2 a_pos;
layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_color;
struct Job { vec4 rect; uvec4 range; };
layout(set = 0, binding = 0, std430) readonly buffer JobTable { Job items[]; } jobs;
layout(set = 1, binding = 0, std140) uniform Screen {
    vec4 transform;
    vec4 u_output; // x: linear-light scale (1 in SDR, SDR white / 80 nits in HDR)
} screen;
layout(location=0) out vec2 v_position;
layout(location=1) out vec4 v_color;
layout(location=2) flat out uvec2 v_range;
vec3 srgbToLinear(vec3 s) {
    return mix(s/12.92,pow((s+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),s));
}
void main() {
    Job j=jobs.items[uint(a_uv.x)];
    uint corner=uint(gl_VertexIndex)&3u;
    vec2 side=vec2((corner==1u||corner==2u)?1:-1,corner>=2u?1:-1);
    vec2 pos=a_pos+side;
    v_position=pos-j.rect.xy;
    v_range=j.range.zy;
    v_color=vec4(srgbToLinear(a_color.rgb)*screen.u_output.x,a_color.a);
    gl_Position=vec4(pos*screen.transform.xy+screen.transform.zw,0,1);
}
