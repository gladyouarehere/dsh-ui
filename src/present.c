#include "internal.h"

bool ns_present(ns_app *app, bool capture, bool *presented)
{
    *presented = false;
    SDL_GPUDevice *device = app->device;
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) return false;
    SDL_GPUTexture *swap = NULL;
    uint32_t w, h;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, app->window, &swap, &w, &h)) {
        SDL_CancelGPUCommandBuffer(cmd);
        return false;
    }
    if (!swap) return SDL_CancelGPUCommandBuffer(cmd);

    SDL_GPUTexture *offscreen = NULL;
    SDL_GPUTransferBuffer *readback = NULL;
    SDL_GPUFence *fence = NULL;
    uint32_t pitch = 0;
    bool ok = false, bgra = false;
    if (capture) {
        /* Swapchain images are write-only. Draw the capture once, then use
           the same sRGB image for both the blit and the CPU download. */
        SDL_GPUTextureFormat fmt = SDL_GetGPUSwapchainTextureFormat(device, app->window);
        bgra = fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB;
        if (!bgra && fmt != SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM_SRGB) {
            SDL_SetError("Capture requires an 8-bit sRGB swapchain (format %d)", (int)fmt);
            goto failed_recording;
        }
        uint64_t aligned = ((uint64_t)w * 4 + 255) & ~UINT64_C(255);
        if (!w || !h || aligned > UINT32_MAX / h) {
            SDL_SetError("Capture exceeds SDL GPU transfer buffer limits");
            goto failed_recording;
        }
        pitch = (uint32_t)aligned;
        SDL_GPUTextureCreateInfo tex = {
            .type = SDL_GPU_TEXTURETYPE_2D, .format = fmt,
            .usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER,
            .width = w, .height = h, .layer_count_or_depth = 1, .num_levels = 1,
            .sample_count = SDL_GPU_SAMPLECOUNT_1
        };
        offscreen = SDL_CreateGPUTexture(device, &tex);
        if (!offscreen) goto failed_recording;
        SDL_GPUTransferBufferCreateInfo buf = {
            .usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, .size = pitch * h
        };
        readback = SDL_CreateGPUTransferBuffer(device, &buf);
        if (!readback) goto failed_recording;
    }

    bool mesh_pass = ns_mesh_active(app);
    if (mesh_pass && !ns_mesh_upload(app, cmd, w, h)) goto failed_recording;

    if (app->batch->quad_count && !ns_quads_upload(app, cmd)) goto failed_recording;
    if (app->batch->job_count && !ns_quads_prepare_text(app, cmd)) goto failed_recording;

    SDL_GPUColorTargetInfo target = {
        .texture = capture ? offscreen : swap, .clear_color = app->clear,
        .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_STORE
    };
    if (mesh_pass) {
        /* 3D clears colour + depth; the UI then composes over it with LOAD. */
        const SDL_GPUDepthStencilTargetInfo depth = {
            .texture = ns_mesh_depth(app), .clear_depth = 0.0f,
            .load_op = SDL_GPU_LOADOP_CLEAR, .store_op = SDL_GPU_STOREOP_DONT_CARE,
            .stencil_load_op = SDL_GPU_LOADOP_CLEAR,
            .stencil_store_op = SDL_GPU_STOREOP_DONT_CARE, .cycle = true,
        };
        SDL_GPURenderPass *mesh_render = SDL_BeginGPURenderPass(cmd, &target, 1, &depth);
        if (!mesh_render) goto failed_recording;
        ns_mesh_record(app, cmd, mesh_render);
        SDL_EndGPURenderPass(mesh_render);
        target.load_op = SDL_GPU_LOADOP_LOAD;
    }
    SDL_GPURenderPass *render = SDL_BeginGPURenderPass(cmd, &target, 1, NULL);
    if (!render) goto failed_recording;
    if (app->batch->quad_count) ns_quads_draw(app, cmd, render, w, h);
    SDL_EndGPURenderPass(render);
    if (!capture) {
        if (!SDL_SubmitGPUCommandBuffer(cmd)) return false;
        app->submitted_ns = SDL_GetTicksNS();
        *presented = true;
        return true;
    }

    SDL_GPUBlitInfo blit = {
        .source = { .texture = offscreen, .w = w, .h = h },
        .destination = { .texture = swap, .w = w, .h = h },
        .load_op = SDL_GPU_LOADOP_DONT_CARE, .filter = SDL_GPU_FILTER_NEAREST
    };
    SDL_BlitGPUTexture(cmd, &blit);
    SDL_GPUCopyPass *copy = SDL_BeginGPUCopyPass(cmd);
    if (!copy) goto failed_recording;
    SDL_GPUTextureRegion region = { .texture = offscreen, .w = w, .h = h, .d = 1 };
    SDL_GPUTextureTransferInfo dst = { .transfer_buffer = readback, .pixels_per_row = pitch / 4, .rows_per_layer = h };
    SDL_DownloadFromGPUTexture(copy, &region, &dst);
    SDL_EndGPUCopyPass(copy);
    fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (!fence) goto done;
    app->submitted_ns = SDL_GetTicksNS();
    *presented = true;
    if (!SDL_WaitForGPUFences(device, true, &fence, 1)) goto done;
    const uint8_t *pixels = SDL_MapGPUTransferBuffer(device, readback, false);
    if (!pixels) goto done;
    ok = ns_write_capture(app->capture_path, pixels, w, h, pitch, bgra);
    SDL_UnmapGPUTransferBuffer(device, readback);
    goto done;

failed_recording:
    /* SDL forbids cancellation once a swapchain texture has been acquired. */
    if (SDL_SubmitGPUCommandBuffer(cmd)) app->submitted_ns = SDL_GetTicksNS();
done:
    if (fence) SDL_ReleaseGPUFence(device, fence);
    if (readback) SDL_ReleaseGPUTransferBuffer(device, readback);
    if (offscreen) SDL_ReleaseGPUTexture(device, offscreen);
    return ok;
}
