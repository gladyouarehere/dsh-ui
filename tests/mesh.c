#include "internal.h"
#include <stddef.h>

#define CHECK(e) do { if (!(e)) return __LINE__; } while (0)
#define CHECK_ERROR(e) do { SDL_ClearError(); CHECK((e) == NS_ERROR && *SDL_GetError()); } while (0)

_Static_assert(sizeof(ns_mesh_vertex) == 20, "mesh vertex stride");
_Static_assert(offsetof(ns_mesh_vertex, x) == 0, "vertex x offset");
_Static_assert(offsetof(ns_mesh_vertex, normal) == 12, "vertex normal offset");
_Static_assert(offsetof(ns_mesh_vertex, color) == 16, "vertex color offset");

static void mul4(float out[16], const float a[16], const float b[16])
{
    for (unsigned col = 0; col < 4; ++col)
        for (unsigned row = 0; row < 4; ++row) {
            float sum = 0;
            for (unsigned k = 0; k < 4; ++k) sum += a[k*4+row] * b[col*4+k];
            out[col*4+row] = sum;
        }
}

static float screen(float clip, float w, float extent)
{
    return (clip / w * 0.5f + 0.5f) * extent;
}

int test_mesh(void)
{
    /* Byte order is what unpackSnorm4x8 / unpackUnorm4x8 read in the shader. */
    CHECK(ns_mesh_pack_normal(&(ns_mesh_vec3){1, -1, 0}) == 0x0000817fu);
    CHECK(ns_mesh_pack_normal(&(ns_mesh_vec3){9, 0, 0}) == 0x0000007fu);
    CHECK(ns_mesh_pack_color(&(ns_color){0x10, 0x40, 0x20, 0xff}) == 0xff204010u);
    CHECK_ERROR(ns_mesh_set(NULL, NULL, 0, NULL, 0));

    /* Front faces are clockwise in y-down framebuffer coordinates, which is
       what the mesh pipeline declares. Use the same reverse-Z camera as the
       smoke program so a convention change fails here first. */
    const float focal = 1.0f / 0.41421356f;
    const float p[16] = {focal,0,0,0, 0,-focal,0,0, 0,0,0,-1, 0,0,0.05f,0};
    const float v[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,-6,1};
    float vp[16];
    mul4(vp, p, v);
    const float corners[3][3] = {{-1,-1,1}, {1,-1,1}, {1,1,1}};
    float screen_xy[3][2];
    for (unsigned i = 0; i < 3; ++i) {
        const float *q = corners[i];
        float clip[4] = {0,0,0,0};
        for (unsigned row = 0; row < 4; ++row)
            clip[row] = vp[row]*q[0] + vp[4+row]*q[1] + vp[8+row]*q[2] + vp[12+row];
        CHECK(clip[3] > 0);
        screen_xy[i][0] = screen(clip[0], clip[3], 800);
        screen_xy[i][1] = screen(clip[1], clip[3], 800);
    }
    const float area2 = (screen_xy[1][0]-screen_xy[0][0]) * (screen_xy[2][1]-screen_xy[0][1]) -
                        (screen_xy[2][0]-screen_xy[0][0]) * (screen_xy[1][1]-screen_xy[0][1]);
    CHECK(area2 < 0);
    return 0;
}
