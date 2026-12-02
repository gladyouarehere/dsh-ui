#include "internal.h"
#include <math.h>
#include <string.h>

extern const uint8_t ns_quad_vert_data[], ns_quad_solid_frag_data[];
extern const size_t ns_quad_vert_size, ns_quad_solid_frag_size;
extern const uint8_t ns_text_vert_data[], ns_quad_text_frag_data[], ns_glyph_comp_data[];
extern const size_t ns_text_vert_size, ns_quad_text_frag_size, ns_glyph_comp_size;
extern const uint8_t ns_quad_image_vert_data[], ns_quad_image_frag_data[];
extern const size_t ns_quad_image_vert_size, ns_quad_image_frag_size;

enum { INDEX_BYTES = NS_MAX_QUADS * 6 * sizeof(uint16_t), PREPARED_STRIDE = 48, GLYPH_THREADS = 64 };

static SDL_GPUGraphicsPipeline *make_pipeline(ns_app *app, uint32_t kind)
{
    SDL_GPUDevice *device = app->device;
    bool text = kind == NS_TEXT_PIPELINE;
    bool image = kind == NS_IMAGE_PIPELINE;
    SDL_GPUShader *vs = SDL_CreateGPUShader(device, &(SDL_GPUShaderCreateInfo){
        .code = text ? ns_text_vert_data : (image ? ns_quad_image_vert_data : ns_quad_vert_data),
        .code_size = text ? ns_text_vert_size : (image ? ns_quad_image_vert_size : ns_quad_vert_size),
        .entrypoint = "main", .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_VERTEX, .num_uniform_buffers = 1,
        .num_storage_buffers = text,
    });
    if (!vs) return NULL;
    SDL_GPUShader *fs = SDL_CreateGPUShader(device, &(SDL_GPUShaderCreateInfo){
        .code = text ? ns_quad_text_frag_data : (image ? ns_quad_image_frag_data : ns_quad_solid_frag_data),
        .code_size = text ? ns_quad_text_frag_size : (image ? ns_quad_image_frag_size : ns_quad_solid_frag_size),
        .entrypoint = "main", .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
        .num_samplers = image ? 1 : 0,
        .num_storage_buffers = text, .num_uniform_buffers = text,
    });
    SDL_GPUGraphicsPipeline *pipeline = NULL;
    if (fs) {
        const SDL_GPUVertexBufferDescription buffer = {
            .pitch = sizeof(ns_vertex), .input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX,
        };
        const SDL_GPUVertexAttribute pos = { .location = 0, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2 };
        const SDL_GPUVertexAttribute color = { .location = (text || image) ? 2 : 1,
            .format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM, .offset = offsetof(ns_vertex, color) };
        const SDL_GPUVertexAttribute attrs[] = {pos, color,
            { .location = 1, .format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, .offset = offsetof(ns_vertex, u) }};
        const SDL_GPUColorTargetDescription target = {
            .format = SDL_GetGPUSwapchainTextureFormat(device, app->window),
            .blend_state = {
                .enable_blend = true,
                .src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA,
                .dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                .color_blend_op = SDL_GPU_BLENDOP_ADD,
                .src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE,
                .dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA,
                .alpha_blend_op = SDL_GPU_BLENDOP_ADD,
            },
        };
        pipeline = SDL_CreateGPUGraphicsPipeline(device, &(SDL_GPUGraphicsPipelineCreateInfo){
            .vertex_shader = vs, .fragment_shader = fs,
            .vertex_input_state = {&buffer, 1, attrs, (text || image) ? 3 : 2},
            .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
            .target_info = { .color_target_descriptions = &target, .num_color_targets = 1 },
        });
        SDL_ReleaseGPUShader(device, fs);
    }
    SDL_ReleaseGPUShader(device, vs);
    return pipeline;
}

static void record_upload(SDL_GPUCopyPass *pass, SDL_GPUTransferBuffer *upload, uint32_t offset,
                          SDL_GPUBuffer *buffer, uint32_t bytes, bool cycle)
{
    const SDL_GPUTransferBufferLocation src = { .transfer_buffer = upload, .offset = offset };
    const SDL_GPUBufferRegion dst = { .buffer = buffer, .size = bytes };
    SDL_UploadToGPUBuffer(pass, &src, &dst, cycle);
}

static bool create_text_resources(ns_app *app)
{
    SDL_GPUDevice *device = app->device;
    app->text_pipeline = make_pipeline(app, NS_TEXT_PIPELINE);
    if (!app->text_pipeline) return false;
    app->image_pipeline = make_pipeline(app, NS_IMAGE_PIPELINE);
    if (!app->image_pipeline) return false;
    app->image_sampler = SDL_CreateGPUSampler(device, &(SDL_GPUSamplerCreateInfo){
        .min_filter = SDL_GPU_FILTER_LINEAR,
        .mag_filter = SDL_GPU_FILTER_LINEAR,
        .mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST,
        .address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
        .address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE,
    });
    if (!app->image_sampler) return false;
    app->glyph_pipeline = SDL_CreateGPUComputePipeline(device, &(SDL_GPUComputePipelineCreateInfo){
        .code = ns_glyph_comp_data, .code_size = ns_glyph_comp_size,
        .entrypoint = "main", .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .num_readonly_storage_buffers = 2, .num_readwrite_storage_buffers = 1,
        .threadcount_x = GLYPH_THREADS, .threadcount_y = 1, .threadcount_z = 1,
    });
    if (!app->glyph_pipeline) return false;
    app->jobs = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
        .size = sizeof app->batch->jobs,
    });
    if (!app->jobs) return false;
    app->prepared = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_WRITE | SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ,
        .size = NS_MAX_PREPARED * PREPARED_STRIDE,
    });
    if (!app->prepared) return false;

    uint32_t count;
    const ns_curve *curves = ns_font_curves(app->font, &count);
    if (!count || count > UINT32_MAX / sizeof *curves)
        return SDL_SetError("Font outline table is empty or too large");
    uint32_t bytes = count * sizeof *curves;
    app->outlines = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_COMPUTE_STORAGE_READ, .size = bytes,
    });
    if (!app->outlines) return false;
    SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bytes,
    });
    if (!upload) return false;
    bool ok = false;
    void *mapped = SDL_MapGPUTransferBuffer(device, upload, false);
    if (mapped) {
        memcpy(mapped, curves, bytes);
        SDL_UnmapGPUTransferBuffer(device, upload);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
        if (cmd) {
            SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
            if (pass) {
                record_upload(pass, upload, 0, app->outlines, bytes, false);
                SDL_EndGPUCopyPass(pass);
                ok = SDL_SubmitGPUCommandBuffer(cmd);
            } else {
                SDL_CancelGPUCommandBuffer(cmd);
            }
        }
    }
    SDL_ReleaseGPUTransferBuffer(device, upload);
    if (ok) ns_font_discard_curves(app->font);
    return ok;
}

bool ns_quads_create(ns_app *app)
{
    SDL_GPUDevice *device = app->device;
    app->quad_pipeline = make_pipeline(app, NS_SOLID);
    if (!app->quad_pipeline) return false;
    app->quad_vertices = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_VERTEX, .size = sizeof app->batch->vertices,
    });
    if (!app->quad_vertices) return false;
    app->quad_indices = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_INDEX, .size = INDEX_BYTES,
    });
    if (!app->quad_indices) return false;
    app->quad_upload = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = sizeof app->batch->vertices + sizeof app->batch->jobs,
    });
    if (!app->quad_upload) return false;

    uint16_t *indices = SDL_MapGPUTransferBuffer(device, app->quad_upload, false);
    if (!indices) return false;
    for (uint32_t i = 0; i < NS_MAX_QUADS; ++i) {
        uint16_t base = (uint16_t)(i * 4);
        indices[0] = base;
        indices[1] = base + 1;
        indices[2] = base + 2;
        indices[3] = base;
        indices[4] = base + 2;
        indices[5] = base + 3;
        indices += 6;
    }
    SDL_UnmapGPUTransferBuffer(device, app->quad_upload);
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) return false;
    SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }
    record_upload(pass, app->quad_upload, 0, app->quad_indices, INDEX_BYTES, false);
    SDL_EndGPUCopyPass(pass);
    return SDL_SubmitGPUCommandBuffer(cmd) && create_text_resources(app);
}

void ns_quads_destroy(ns_app *app)
{
    SDL_GPUDevice *device = app->device;
    if (app->quad_upload) SDL_ReleaseGPUTransferBuffer(device, app->quad_upload);
    if (app->quad_indices) SDL_ReleaseGPUBuffer(device, app->quad_indices);
    if (app->quad_vertices) SDL_ReleaseGPUBuffer(device, app->quad_vertices);
    if (app->quad_pipeline) SDL_ReleaseGPUGraphicsPipeline(device, app->quad_pipeline);
    if (app->text_pipeline) SDL_ReleaseGPUGraphicsPipeline(device, app->text_pipeline);
    if (app->image_pipeline) SDL_ReleaseGPUGraphicsPipeline(device, app->image_pipeline);
    if (app->image_sampler) SDL_ReleaseGPUSampler(device, app->image_sampler);
    if (app->glyph_pipeline) SDL_ReleaseGPUComputePipeline(device, app->glyph_pipeline);
    if (app->outlines) SDL_ReleaseGPUBuffer(device, app->outlines);
    if (app->jobs) SDL_ReleaseGPUBuffer(device, app->jobs);
    if (app->prepared) SDL_ReleaseGPUBuffer(device, app->prepared);
}

bool ns_quads_upload(ns_app *app, SDL_GPUCommandBuffer *cmd)
{
    uint32_t bytes = app->batch->quad_count * sizeof app->batch->vertices[0];
    uint32_t job_bytes = app->batch->job_count * sizeof app->batch->jobs[0];
    uint8_t *mapped = SDL_MapGPUTransferBuffer(app->device, app->quad_upload, true);
    if (!mapped) return false;
    memcpy(mapped, app->batch->vertices, bytes);
    if (job_bytes) memcpy(mapped + bytes, app->batch->jobs, job_bytes);
    SDL_UnmapGPUTransferBuffer(app->device, app->quad_upload);
    SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) return false;
    record_upload(pass, app->quad_upload, 0, app->quad_vertices, bytes, true);
    if (job_bytes) record_upload(pass, app->quad_upload, bytes, app->jobs, job_bytes, true);
    SDL_EndGPUCopyPass(pass);
    return true;
}

bool ns_quads_prepare_text(ns_app *app, SDL_GPUCommandBuffer *cmd)
{
    const SDL_GPUStorageBufferReadWriteBinding output = { .buffer = app->prepared, .cycle = true };
    SDL_GPUComputePass *pass = SDL_BeginGPUComputePass(cmd, NULL, 0, &output, 1);
    if (!pass) return false;
    SDL_BindGPUComputePipeline(pass, app->glyph_pipeline);
    SDL_GPUBuffer *inputs[] = {app->outlines, app->jobs};
    SDL_BindGPUComputeStorageBuffers(pass, 0, inputs, SDL_arraysize(inputs));
    SDL_DispatchGPUCompute(pass, app->batch->job_count, 1, 1);
    SDL_EndGPUComputePass(pass);
    return true;
}

void ns_quads_draw(ns_app *app, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *render,
                   uint32_t width, uint32_t height)
{
    const float output[] = {2.0f / width, -2.0f / height, -1.0f, 1.0f,
        app->color.luminance_scale, 0.0f, 0.0f, 0.0f};
    SDL_PushGPUVertexUniformData(cmd, 0, output, sizeof output);
    const SDL_GPUBufferBinding vertex = { .buffer = app->quad_vertices };
    const SDL_GPUBufferBinding index = { .buffer = app->quad_indices };
    SDL_BindGPUVertexBuffers(render, 0, &vertex, 1);
    SDL_BindGPUIndexBuffer(render, &index, SDL_GPU_INDEXELEMENTSIZE_16BIT);
    uint32_t pipeline = UINT32_MAX;
    const ns_image *bound_image = NULL;
    bool text_bound = false;
    for (uint32_t i = 0; i < app->batch->op_count; ++i) {
        const ns_draw_op *op = &app->batch->ops[i];
        const ns_rect *r = &op->clip;
        double x = SDL_clamp((double)r->x, 0.0, (double)width);
        double y = SDL_clamp((double)r->y, 0.0, (double)height);
        double right = SDL_min((double)r->x + r->w, (double)width);
        double bottom = SDL_min((double)r->y + r->h, (double)height);
        if (right - x < 1.0 || bottom - y < 1.0) continue;
        if (pipeline != op->pipeline) {
            pipeline = op->pipeline;
            bound_image = NULL;
            SDL_GPUGraphicsPipeline *gpu_pipe = pipeline == NS_SOLID ? app->quad_pipeline :
                (pipeline == NS_IMAGE_PIPELINE ? app->image_pipeline : app->text_pipeline);
            SDL_BindGPUGraphicsPipeline(render, gpu_pipe);
            if (pipeline == NS_TEXT_PIPELINE && !text_bound) {
                const float sharpen[] = {app->text_sharpen, 0, 0, 0};
                SDL_PushGPUFragmentUniformData(cmd, 0, sharpen, sizeof sharpen);
                SDL_BindGPUVertexStorageBuffers(render, 0, &app->jobs, 1);
                SDL_BindGPUFragmentStorageBuffers(render, 0, &app->prepared, 1);
                text_bound = true;
            }
        }
        if (pipeline == NS_IMAGE_PIPELINE && op->image && op->image != bound_image) {
            const SDL_GPUTextureSamplerBinding binding = {
                .texture = op->image->texture,
                .sampler = app->image_sampler,
            };
            SDL_BindGPUFragmentSamplers(render, 0, &binding, 1);
            bound_image = op->image;
        }
        const SDL_Rect clip = {(int)x, (int)y, (int)(right - x), (int)(bottom - y)};
        SDL_SetGPUScissor(render, &clip);
        SDL_DrawGPUIndexedPrimitives(render, op->count * 6, 1, op->first * 6, 0, 0);
    }
}

static bool clear_image(ns_app *app, ns_image *img)
{
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(app->device);
    if (!cmd) return false;
    bool ok = false;
    SDL_GPURenderPass *pass = SDL_BeginGPURenderPass(cmd, &(SDL_GPUColorTargetInfo){
        .texture = img->texture, .clear_color = {0, 0, 0, 0},
        .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE,
    }, 1, NULL);
    if (pass) {
        SDL_EndGPURenderPass(pass);
        ok = SDL_SubmitGPUCommandBuffer(cmd);
    } else {
        SDL_CancelGPUCommandBuffer(cmd);
    }
    return ok;
}

static bool upload_image_rgba(ns_app *app, ns_image *img, const uint8_t *rgba)
{
    uint32_t bytes = img->width * img->height * 4u;
    SDL_GPUTransferBuffer *upload = SDL_CreateGPUTransferBuffer(app->device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD, .size = bytes,
    });
    if (!upload) return false;
    bool ok = false;
    void *mapped = SDL_MapGPUTransferBuffer(app->device, upload, false);
    if (mapped) {
        memcpy(mapped, rgba, bytes);
        SDL_UnmapGPUTransferBuffer(app->device, upload);
        SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(app->device);
        if (cmd) {
            SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
            if (pass) {
                const SDL_GPUTextureTransferInfo src = {
                    .transfer_buffer = upload, .offset = 0,
                    .pixels_per_row = img->width, .rows_per_layer = img->height,
                };
                const SDL_GPUTextureRegion dst = {
                    .texture = img->texture, .w = img->width, .h = img->height, .d = 1,
                };
                SDL_UploadToGPUTexture(pass, &src, &dst, true);
                SDL_EndGPUCopyPass(pass);
                ok = SDL_SubmitGPUCommandBuffer(cmd);
            } else {
                SDL_CancelGPUCommandBuffer(cmd);
            }
        }
    }
    SDL_ReleaseGPUTransferBuffer(app->device, upload);
    return ok;
}

static void release_image(ns_app *app, ns_image *img)
{
    if (img->texture) SDL_ReleaseGPUTexture(app->device, img->texture);
    ns_image **link = &app->images;
    while (*link && *link != img) link = &(*link)->next;
    if (*link) *link = img->next;
    SDL_free(img);
}

void ns_images_release_pending(ns_app *app)
{
    while (app->pending_images) {
        ns_image *img = app->pending_images;
        app->pending_images = img->pending_next;
        img->pending_next = NULL;
        release_image(app, img);
    }
}

void ns_images_invalidate(ns_app *app)
{
    ns_images_release_pending(app);
    for (ns_image *img = app->images; img; img = img->next) {
        if (img->texture) SDL_ReleaseGPUTexture(app->device, img->texture);
        img->texture = NULL;
        img->app = NULL;
    }
}

ns_image *ns_image_create(ns_app *app, uint32_t width, uint32_t height, const uint8_t *rgba)
{
    if (!app || !app->device || !width || !height ||
        (uint64_t)width * height > UINT32_MAX / 4u) {
        SDL_SetError("Expected valid app and nonzero image dimensions within upload limit");
        return NULL;
    }
    ns_image *img = SDL_calloc(1, sizeof *img);
    if (!img) return NULL;
    img->app = app;
    img->width = width;
    img->height = height;
    const bool blank = !rgba;
    img->texture = SDL_CreateGPUTexture(app->device, &(SDL_GPUTextureCreateInfo){
        .type = SDL_GPU_TEXTURETYPE_2D,
        .format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB,
        .usage = SDL_GPU_TEXTUREUSAGE_SAMPLER |
            (blank ? SDL_GPU_TEXTUREUSAGE_COLOR_TARGET : 0),
        .width = width, .height = height, .layer_count_or_depth = 1, .num_levels = 1,
    });
    if (!img->texture) {
        SDL_free(img);
        return NULL;
    }
    img->version = ++app->image_generation;
    img->next = app->images;
    app->images = img;
    if (!(blank ? clear_image(app, img) : upload_image_rgba(app, img, rgba))) {
        release_image(app, img);
        return NULL;
    }
    return img;
}

ns_status ns_image_update(ns_app *app, ns_image *image, const uint8_t *rgba)
{
    if (!app || !image || image->app != app || !image->texture || image->pending_destroy || !rgba) {
        SDL_SetError("Expected valid app, image and RGBA pixels");
        return NS_ERROR;
    }
    if (app->in_frame) {
        SDL_SetError("Cannot update an image inside a frame");
        return NS_ERROR;
    }
    if (!upload_image_rgba(app, image, rgba)) return NS_ERROR;
    image->version = ++app->image_generation;
    return NS_OK;
}

void ns_image_destroy(ns_app *app, ns_image *image)
{
    if (!image) return;
    ns_app *owner = image->app;
    if (app && owner && app != owner) {
        SDL_SetError("Image belongs to a different app");
        return;
    }
    if (!owner) { /* its app is gone; the handle is just a stale allocation */
        SDL_free(image);
        return;
    }
    if (owner->in_frame) {
        if (image->pending_destroy) return;
        image->pending_destroy = true;
        image->pending_next = owner->pending_images;
        owner->pending_images = image;
        return;
    }
    release_image(owner, image);
}

ns_status ns_image_size(const ns_image *image, uint32_t *width, uint32_t *height)
{
    if (!image) {
        SDL_SetError("Expected valid image");
        return NS_ERROR;
    }
    if (width) *width = image->width;
    if (height) *height = image->height;
    return NS_OK;
}

ns_status ns_image_draw(ns_app *app, const ns_image *image, const ns_rect *rect,
                        const ns_color *tint)
{
    if (!app || !app->in_frame || !image || image->app != app || !image->texture ||
        image->pending_destroy || !rect ||
        !isfinite(rect->x) || !isfinite(rect->y) || !isfinite(rect->w) || !isfinite(rect->h) ||
        rect->w < 0.0f || rect->h < 0.0f) {
        SDL_SetError("Expected valid image and rect inside a frame");
        return NS_ERROR;
    }
    const ns_color white = {255, 255, 255, 255};
    return ns_batch_emit_image(app->batch, rect, tint ? tint : &white, image, image->version)
        ? NS_OK : NS_ERROR;
}
