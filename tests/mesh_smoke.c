#include "nitrostack.h"
#include "gpu/mesh.h"
#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>

/* Bounded real-GPU check: a depth-tested indexed cube pair with a 2D UI
 * overlay, plus an sRGB PNG capture on the requested frame. */

static void mul4(float out[16], const float a[16], const float b[16])
{
    for (unsigned col = 0; col < 4; ++col)
        for (unsigned row = 0; row < 4; ++row) {
            float sum = 0;
            for (unsigned k = 0; k < 4; ++k) sum += a[k*4+row] * b[col*4+k];
            out[col*4+row] = sum;
        }
}

static ns_mesh_scene camera(float aspect)
{
    const float focal = 1.0f / 0.41421356f; /* 45-degree vertical FOV */
    const float p[16] = {focal/aspect,0,0,0, 0,-focal,0,0, 0,0,0,-1, 0,0,0.05f,0};
    const float v[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,-6,1};
    ns_mesh_scene scene;
    memset(&scene, 0, sizeof scene);
    mul4(scene.view_projection, p, v);
    scene.params[0] = 1.0f;
    scene.params[1] = 0.4f;
    scene.params[2] = 0.8f;
    scene.params[3] = 0.45f;
    return scene;
}

static int capture_written(const ns_app_options *options)
{
    if (!options->capture_path.len) return 1;
    FILE *f = fopen((const char *)options->capture_path.data, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    long bytes = ftell(f);
    fclose(f);
    return bytes > 0;
}

int main(int argc, char **argv)
{
    if (ns_api_version() != NS_API_VERSION) {
        fputs("mesh-smoke: ABI mismatch\n", stderr);
        return 2;
    }
    ns_app_options options;
    ns_app_options_init(&options);
    options.title = (ns_string){(const uint8_t *)"mesh smoke", 10};
    options.app_id = (ns_string){(const uint8_t *)"nitrostack-mesh-smoke", 21};
    options.frames = 60;
    if (ns_args_parse(argc, (const char *const *)argv, &options) != NS_OK) {
        fprintf(stderr, "%s\nusage: mesh-smoke [--frames N] [--window WxH] [--capture PATH] [--capture-frame M]\n",
                ns_last_error(NULL));
        return 2;
    }
    ns_app *app = ns_app_create(&options);
    if (!app) {
        fprintf(stderr, "mesh-smoke: %s\n", ns_last_error(NULL));
        return 1;
    }
    ns_mesh *mesh = ns_mesh_create(app);
    if (!mesh) goto failed;
    /* Near cube first: without the depth test the far one would paint over it. */
    if (ns_mesh_box(mesh, &(ns_mesh_vec3){0, 0, 1}, &(ns_mesh_vec3){0.55f, 0.55f, 0.55f},
                    &(ns_color){0x20, 0xd0, 0xd8, 255}) != NS_OK ||
        ns_mesh_box(mesh, &(ns_mesh_vec3){0, 0, -0.5f}, &(ns_mesh_vec3){1.3f, 1.3f, 1.3f},
                    &(ns_color){0xd0, 0x30, 0x70, 255}) != NS_OK)
        goto failed;

    const uint8_t label[] = "3D mesh under 2D UI";
    uint64_t frames = 0;
    int result = 0;
    while (frames < options.frames) {
        ns_frame frame;
        if (ns_frame_begin(app, &frame) != NS_OK) goto failed;
        int quit = 0;
        for (size_t i = 0; i < frame.event_count; ++i) {
            const ns_event *event = &frame.events[i];
            if (event->type == NS_QUIT || (event->type == NS_KEY_DOWN && event->key == SDLK_ESCAPE))
                quit = 1;
        }
        if (quit) break;
        ns_mesh_scene scene = camera((float)frame.width / (float)frame.height);
        if (ns_mesh_draw(app, mesh, &scene) != NS_OK ||
            ns_quad(app, &(ns_rect){0, 0, (float)frame.width, 20},
                    &(ns_color){0xf0, 0xf0, 0xf5, 255}) != NS_OK ||
            ns_quad(app, &(ns_rect){20, 40, 180, 40},
                    &(ns_color){0xff, 0xff, 0xff, 48}) != NS_OK ||
            ns_text_run(app, 24, 68, label, sizeof label - 1, 16,
                        &(ns_color){0xe8, 0xe8, 0xec, 255}) != NS_OK)
            goto failed;
        uint64_t submitted;
        if (ns_frame_end(app, &submitted) != NS_OK) goto failed;
        if (submitted) ++frames;
    }
    ns_stats stats;
    if (ns_app_stats(app, &stats) != NS_OK) goto failed;
    if (stats.presented_frames != options.frames || !capture_written(&options)) {
        fputs("mesh-smoke: missing presents or capture\n", stderr);
        result = 1;
    }
    fprintf(stderr, "mesh-smoke presents=%" PRIu64 " idle=%" PRIu64 " skipped=%" PRIu64 "\n",
            stats.presented_frames, stats.idle_frames, stats.draws_skipped);
    goto done;
failed:
    fprintf(stderr, "mesh-smoke: %s\n", ns_last_error(app));
    result = 1;
done:
    ns_mesh_destroy(app, mesh);
    ns_app_destroy(app);
    return result;
}
