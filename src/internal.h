#ifndef NS_INTERNAL_H
#define NS_INTERNAL_H
#include "nitrostack_color.h"
#include <SDL3/SDL.h>
#include "events.h"
#include "batch.h"
#include "font.h"
#include "script.h"
#include "gpu/mesh.h"

enum { NS_STATS_WINDOW = 512 };
typedef struct {
    uint64_t samples[NS_STATS_WINDOW];
    unsigned next, count;
} ns_timing;

struct ns_image {
    SDL_GPUTexture *texture;
    ns_app *app;
    struct ns_image *next, *pending_next;
    uint32_t width, height;
    uint64_t version;
    bool pending_destroy;
};

struct ns_app {
    SDL_Window *window;
    SDL_GPUDevice *device;
    SDL_GPUGraphicsPipeline *quad_pipeline, *text_pipeline, *image_pipeline;
    SDL_GPUComputePipeline *glyph_pipeline;
    SDL_GPUSampler *image_sampler;
    SDL_GPUBuffer *quad_vertices, *quad_indices, *outlines, *jobs, *prepared;
    SDL_GPUTransferBuffer *quad_upload;
    ns_batch *batch;
    ns_mesh *mesh;
    ns_mesh *meshes, *pending_meshes;
    ns_mesh_scene mesh_scene;
    ns_image *images, *pending_images;
    uint64_t image_generation;
    SDL_AtomicInt wake_requested, wake_queued;
    bool video, claimed, in_frame, idle_wait, unavailable, last_draw_valid;
    SDL_FColor clear;
    ns_color_info color;
    char *capture_path;
    uint64_t capture_frame, frame_limit, present_count, submitted_ns;
    uint64_t wake_ns, last_fingerprint, previous_submit_ns, input_start_ns;
    uint64_t idle_frames, draws_skipped;
    uint32_t width, height, overlay_from, overlay_to;
    enum { NS_OVERLAY_NONE, NS_OVERLAY_OPEN, NS_OVERLAY_CLOSED } overlay;
    ns_timing frame_times, input_times;
    ns_script script;
    bool script_emitted;
    ns_event_buffer input;
    uint32_t focused_pane, drag_button, drag_pane;
    float pointer_x, pointer_y;
    bool pointer_known, text_entry, preedit;
    ns_font *font;
    float text_sharpen;
    void *loaded_font;
};
extern const unsigned char ns_font_data[];
extern const size_t ns_font_size;
bool ns_quads_create(ns_app *app);
void ns_quads_destroy(ns_app *app);
bool ns_quads_upload(ns_app *app, SDL_GPUCommandBuffer *cmd);
bool ns_quads_prepare_text(ns_app *app, SDL_GPUCommandBuffer *cmd);
void ns_quads_draw(ns_app *app, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *render,
                   uint32_t width, uint32_t height);
bool ns_mesh_active(const ns_app *app);
bool ns_mesh_upload(ns_app *app, SDL_GPUCommandBuffer *cmd, uint32_t width, uint32_t height);
SDL_GPUTexture *ns_mesh_depth(const ns_app *app);
void ns_mesh_record(ns_app *app, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *render);
void ns_meshes_release_pending(ns_app *app);
void ns_meshes_invalidate(ns_app *app);
uint64_t ns_mesh_fingerprint(const ns_app *app);
uint32_t ns_wake_event_type(void);
void ns_images_release_pending(ns_app *app);
void ns_images_invalidate(ns_app *app);
bool ns_present(ns_app *app, bool capture, bool *presented);
bool ns_pump(ns_app *app, ns_frame *frame);
bool ns_write_capture(const char *path, const uint8_t *pixels, uint32_t width,
                      uint32_t height, uint32_t pitch, bool bgra);
void ns_events_free(ns_app *app);
#endif
