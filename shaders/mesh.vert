#version 450
// mesh.vert — depth-tested 3D pass, drawn before the 2D UI over the same
// colour target. SDL_gpu has no portable way to push a buffer device address,
// so the vertex table is a normal set 0 / binding 0 read-only storage buffer
// (SDL_BindGPUVertexStorageBuffers). The index buffer still feeds the index,
// so vertex reuse stays a fixed-function job.
//
// Faces are flat — one normal and one colour per face — so lighting is exact
// at the vertices and interpolation adds nothing. Doing it here rather than
// per fragment also keeps the sRGB EOTF off the fragment path, exactly as
// quad.vert does for the 2D pipelines. Everything downstream is LINEAR light.
struct MeshVertex { float px; float py; float pz; uint normal; uint color; };
layout(set = 0, binding = 0, std430) readonly buffer VertexTable {
    MeshVertex items[];
} vertices;
layout(set = 1, binding = 0, std140) uniform PC {
    mat4 u_view_projection;
    // x: linear luminance scale (1.0 in SDR). yzw: world-space light direction.
    vec4 u_params;
    // x: swapchain white scale (1 in SDR, nits/80 in HDR), as quad.vert's u_output.
    vec4 u_output;
} pc;
layout(location=0) out vec4 v_color;
vec3 srgbToLinear(vec3 s) {
    return mix(s/12.92,pow((s+0.055)/1.055,vec3(2.4)),step(vec3(0.04045),s));
}
void main() {
    MeshVertex v = vertices.items[gl_VertexIndex];
    vec3 normal = normalize(unpackSnorm4x8(v.normal).xyz);
    vec4 color = unpackUnorm4x8(v.color);
    float lambert = max(dot(normal, normalize(pc.u_params.yzw)), 0.0);
    // Ambient floor so an unlit face is readable rather than black.
    float shade = 0.30 + 0.70 * lambert;
    v_color = vec4(srgbToLinear(color.rgb) * shade * pc.u_params.x * pc.u_output.x, color.a);
    gl_Position = pc.u_view_projection * vec4(v.px, v.py, v.pz, 1.0);
}
