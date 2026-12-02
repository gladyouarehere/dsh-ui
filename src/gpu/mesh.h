#ifndef NS_MESH_H
#define NS_MESH_H
#include "nitrostack.h"

/* Optional depth-tested 3D pass under the 2D UI. Geometry is caller-built
 * into a bounded mesh handle; one ns_mesh_draw call per frame binds it for
 * the next present. No mesh (or an empty one) leaves the 2D path unchanged. */

#define NS_MESH_MAX_VERTICES 4096u
#define NS_MESH_MAX_INDICES 6144u

typedef struct { float x, y, z; } ns_mesh_vec3;
/* Frozen 20-byte vertex: three floats, then packed snorm8 normal / unorm8
 * sRGB colour. Scalar members keep the std430 stride at 20, like mesh.vert. */
typedef struct {
    float x, y, z;
    uint32_t normal, color;
} ns_mesh_vertex;
/* view_projection is column-major, as a GLSL mat4 uniform.
 * params.x is an extra scene luminance multiplier (1.0 for standard SDR/HDR;
 * swapchain HDR luminance_scale is applied automatically); params.yzw is the
 * world light direction (zero defaults to (0, 1, 0)). */
typedef struct {
    float view_projection[16];
    float params[4];
} ns_mesh_scene;

typedef struct ns_mesh ns_mesh;

NS_API ns_mesh *ns_mesh_create(ns_app *app);
NS_API void ns_mesh_destroy(ns_app *app, ns_mesh *mesh);
NS_API uint32_t ns_mesh_pack_normal(const ns_mesh_vec3 *n);
NS_API uint32_t ns_mesh_pack_color(const ns_color *color);
NS_API void ns_mesh_reset(ns_mesh *mesh);
/* Raw geometry: counts are bounded and every index must be in range. */
NS_API ns_status ns_mesh_set(ns_mesh *mesh, const ns_mesh_vertex *vertices, size_t vertex_count,
                             const uint32_t *indices, size_t index_count);
/* Builders append in place; all three fail without a partial append on overflow. */
NS_API ns_status ns_mesh_quad(ns_mesh *mesh, const ns_mesh_vec3 *center, const ns_mesh_vec3 *u,
                              const ns_mesh_vec3 *v, const ns_mesh_vec3 *normal,
                              const ns_color *color);
NS_API ns_status ns_mesh_box(ns_mesh *mesh, const ns_mesh_vec3 *center, const ns_mesh_vec3 *half,
                             const ns_color *color);
NS_API ns_status ns_mesh_beam(ns_mesh *mesh, const ns_mesh_vec3 *a, const ns_mesh_vec3 *b,
                              float radius, const ns_color *color);
/* Pass NULL mesh to stop drawing 3D; the scene is copied for that frame. */
NS_API ns_status ns_mesh_draw(ns_app *app, ns_mesh *mesh, const ns_mesh_scene *scene);
#endif
