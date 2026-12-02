#include "internal.h"
#include "gpu/mesh.h"
#include <math.h>
#include <string.h>

extern const uint8_t ns_mesh_vert_data[], ns_mesh_frag_data[];
extern const size_t ns_mesh_vert_size, ns_mesh_frag_size;

enum { MESH_VERTEX_BYTES = NS_MESH_MAX_VERTICES * (int)sizeof(ns_mesh_vertex),
       MESH_INDEX_BYTES = NS_MESH_MAX_INDICES * (int)sizeof(uint32_t) };

struct ns_mesh {
    ns_mesh_vertex *vertices;
    uint32_t *indices;
    uint32_t vertex_count, index_count;
    ns_app *app;
    struct ns_mesh *next, *pending_next;
    uint64_t version;
    bool pending_destroy;
    SDL_GPUGraphicsPipeline *pipeline;
    SDL_GPUBuffer *vertex_buffer, *index_buffer;
    SDL_GPUTransferBuffer *upload;
    SDL_GPUTexture *depth;
    uint32_t depth_width, depth_height;
};

static bool finite_vec3(const ns_mesh_vec3 *v)
{
    return v && isfinite(v->x) && isfinite(v->y) && isfinite(v->z);
}

static ns_mesh_vec3 vec(float x, float y, float z) { return (ns_mesh_vec3){x, y, z}; }
static ns_mesh_vec3 add(ns_mesh_vec3 a, ns_mesh_vec3 b) { return vec(a.x+b.x, a.y+b.y, a.z+b.z); }
static ns_mesh_vec3 sub(ns_mesh_vec3 a, ns_mesh_vec3 b) { return vec(a.x-b.x, a.y-b.y, a.z-b.z); }
static ns_mesh_vec3 scale(ns_mesh_vec3 a, float s) { return vec(a.x*s, a.y*s, a.z*s); }
static ns_mesh_vec3 cross(ns_mesh_vec3 a, ns_mesh_vec3 b)
{
    return vec(a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x);
}
static ns_mesh_vec3 direction(ns_mesh_vec3 a, ns_mesh_vec3 fallback)
{
    float len2 = a.x*a.x + a.y*a.y + a.z*a.z;
    if (!isfinite(len2) || !(len2 > 0.0f)) return fallback;
    return scale(a, 1.0f / sqrtf(len2));
}
static float axis(ns_mesh_vec3 v, unsigned i) { return i == 0 ? v.x : (i == 1 ? v.y : v.z); }
static ns_mesh_vec3 basis(unsigned i)
{
    return i == 0 ? vec(1,0,0) : (i == 1 ? vec(0,1,0) : vec(0,0,1));
}

static uint32_t pack_component(float value)
{
    if (!isfinite(value)) return 0;
    value = fminf(1.0f, fmaxf(-1.0f, value));
    return (uint32_t)(uint8_t)(int8_t)lroundf(value * 127.0f);
}

uint32_t ns_mesh_pack_normal(const ns_mesh_vec3 *n)
{
    if (!n) return 0;
    return pack_component(n->x) | (pack_component(n->y) << 8) | (pack_component(n->z) << 16);
}

uint32_t ns_mesh_pack_color(const ns_color *color)
{
    if (!color) return 0;
    return (uint32_t)color->r | ((uint32_t)color->g << 8) |
           ((uint32_t)color->b << 16) | ((uint32_t)color->a << 24);
}

static bool reserve(ns_mesh *mesh, uint32_t vertices, uint32_t indices)
{
    if (!mesh) {
        SDL_SetError("Expected a mesh");
        return false;
    }
    if (mesh->vertex_count + vertices > NS_MESH_MAX_VERTICES ||
        mesh->index_count + indices > NS_MESH_MAX_INDICES) {
        SDL_SetError("Mesh capacity exceeded");
        return false;
    }
    return true;
}

void ns_mesh_reset(ns_mesh *mesh)
{
    if (mesh) {
        mesh->vertex_count = mesh->index_count = 0;
        ++mesh->version;
    }
}

ns_status ns_mesh_set(ns_mesh *mesh, const ns_mesh_vertex *vertices, size_t vertex_count,
                      const uint32_t *indices, size_t index_count)
{
    if (!reserve(mesh, 0, 0) || !vertices || !indices ||
        vertex_count > NS_MESH_MAX_VERTICES || index_count > NS_MESH_MAX_INDICES) {
        SDL_SetError("Expected valid mesh geometry within capacity");
        return NS_ERROR;
    }
    for (size_t i = 0; i < index_count; ++i)
        if (indices[i] >= vertex_count) {
            SDL_SetError("Mesh index out of range");
            return NS_ERROR;
        }
    if (vertex_count) memcpy(mesh->vertices, vertices, vertex_count * sizeof *vertices);
    if (index_count) memcpy(mesh->indices, indices, index_count * sizeof *indices);
    mesh->vertex_count = (uint32_t)vertex_count;
    mesh->index_count = (uint32_t)index_count;
    ++mesh->version;
    return NS_OK;
}

ns_status ns_mesh_quad(ns_mesh *mesh, const ns_mesh_vec3 *center, const ns_mesh_vec3 *u,
                       const ns_mesh_vec3 *v, const ns_mesh_vec3 *normal,
                       const ns_color *color)
{
    if (!finite_vec3(center) || !finite_vec3(u) || !finite_vec3(v) ||
        !finite_vec3(normal) || !color || !reserve(mesh, 4, 6)) {
        SDL_SetError("Expected a mesh quad with finite vectors and a color");
        return NS_ERROR;
    }
    const ns_mesh_vec3 c = *center, du = *u, dv = *v;
    const ns_mesh_vec3 corners[] = {
        sub(sub(c, du), dv), add(sub(c, du), dv),
        add(add(c, du), dv), sub(add(c, du), dv),
    };
    const ns_mesh_vec3 n = (normal->x == 0.0f && normal->y == 0.0f && normal->z == 0.0f)
        ? vec(0.0f, 1.0f, 0.0f) : *normal;
    const uint32_t normal_bits = ns_mesh_pack_normal(&n);
    const uint32_t color_bits = ns_mesh_pack_color(color);
    const uint32_t base = mesh->vertex_count;
    for (size_t i = 0; i < SDL_arraysize(corners); ++i)
        mesh->vertices[mesh->vertex_count++] = (ns_mesh_vertex){
            corners[i].x, corners[i].y, corners[i].z, normal_bits, color_bits,
        };
    const uint32_t tris[] = {base, base+1, base+2, base, base+2, base+3};
    memcpy(mesh->indices + mesh->index_count, tris, sizeof tris);
    mesh->index_count += SDL_arraysize(tris);
    ++mesh->version;
    return NS_OK;
}

ns_status ns_mesh_box(ns_mesh *mesh, const ns_mesh_vec3 *center, const ns_mesh_vec3 *half,
                      const ns_color *color)
{
    if (!finite_vec3(center) || !finite_vec3(half) || !color || !reserve(mesh, 24, 36)) {
        SDL_SetError("Expected a mesh box with finite center, half extent and color within capacity");
        return NS_ERROR;
    }
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned s = 0; s < 2; ++s) {
            const float sign = s ? -1.0f : 1.0f;
            const ns_mesh_vec3 normal = scale(basis(i), sign);
            const ns_mesh_vec3 u = scale(basis((i+1)%3), sign);
            const ns_mesh_vec3 v = basis((i+2)%3);
            const ns_mesh_vec3 face = add(*center, scale(normal, axis(*half, i)));
            const ns_mesh_vec3 fu = scale(u, axis(*half, (i+1)%3));
            const ns_mesh_vec3 fv = scale(v, axis(*half, (i+2)%3));
            ns_status st = ns_mesh_quad(mesh, &face, &fu, &fv, &normal, color);
            if (st != NS_OK) return st;
        }
    }
    return NS_OK;
}

ns_status ns_mesh_beam(ns_mesh *mesh, const ns_mesh_vec3 *a, const ns_mesh_vec3 *b, float radius,
                       const ns_color *color)
{
    if (!finite_vec3(a) || !finite_vec3(b) || !isfinite(radius) || !color || !reserve(mesh, 16, 24)) {
        SDL_SetError("Expected a mesh beam with finite endpoints, radius and color within capacity");
        return NS_ERROR;
    }
    const ns_mesh_vec3 along = sub(*b, *a);
    const ns_mesh_vec3 dir = direction(along, vec(0,1,0));
    const ns_mesh_vec3 seed = fabsf(dir.y) < 0.9f ? vec(0,1,0) : vec(1,0,0);
    const ns_mesh_vec3 u = scale(direction(cross(dir, seed), vec(1,0,0)), radius);
    const ns_mesh_vec3 v = scale(direction(cross(dir, u), vec(0,0,1)), radius);
    const ns_mesh_vec3 half = scale(along, 0.5f);
    const ns_mesh_vec3 center = add(*a, half);
    const ns_mesh_vec3 un = direction(u, vec(1,0,0));
    const ns_mesh_vec3 vn = direction(v, vec(0,0,1));
    ns_status st;
    // Four side faces; the ends are hidden inside the nodes they join.
    const ns_mesh_vec3 mu = scale(u, -1), mun = scale(un, -1), mvn = scale(vn, -1);
    const ns_mesh_vec3 p1 = add(center, u), p2 = sub(center, u);
    const ns_mesh_vec3 p3 = add(center, v), p4 = sub(center, v);
    if ((st = ns_mesh_quad(mesh, &p1, &half, &v, &un, color)) != NS_OK ||
        (st = ns_mesh_quad(mesh, &p2, &v, &half, &mun, color)) != NS_OK ||
        (st = ns_mesh_quad(mesh, &p3, &mu, &half, &vn, color)) != NS_OK ||
        (st = ns_mesh_quad(mesh, &p4, &half, &mu, &mvn, color)) != NS_OK)
        return st;
    return NS_OK;
}

static bool create_pipeline(ns_mesh *mesh, ns_app *app)
{
    SDL_GPUDevice *device = app->device;
    SDL_GPUShader *vs = SDL_CreateGPUShader(device, &(SDL_GPUShaderCreateInfo){
        .code = ns_mesh_vert_data, .code_size = ns_mesh_vert_size,
        .entrypoint = "main", .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_VERTEX, .num_storage_buffers = 1, .num_uniform_buffers = 1,
    });
    if (!vs) return false;
    SDL_GPUShader *fs = SDL_CreateGPUShader(device, &(SDL_GPUShaderCreateInfo){
        .code = ns_mesh_frag_data, .code_size = ns_mesh_frag_size,
        .entrypoint = "main", .format = SDL_GPU_SHADERFORMAT_SPIRV,
        .stage = SDL_GPU_SHADERSTAGE_FRAGMENT,
    });
    if (!fs) {
        SDL_ReleaseGPUShader(device, vs);
        return false;
    }
    const SDL_GPUColorTargetDescription target = {
        .format = SDL_GetGPUSwapchainTextureFormat(device, app->window),
    };
    mesh->pipeline = SDL_CreateGPUGraphicsPipeline(device, &(SDL_GPUGraphicsPipelineCreateInfo){
        .vertex_shader = vs, .fragment_shader = fs,
        .primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST,
        .rasterizer_state = {
            .fill_mode = SDL_GPU_FILLMODE_FILL, .cull_mode = SDL_GPU_CULLMODE_BACK,
            .front_face = SDL_GPU_FRONTFACE_CLOCKWISE, .enable_depth_clip = true,
        },
        .depth_stencil_state = {
            .compare_op = SDL_GPU_COMPAREOP_GREATER,
            .enable_depth_test = true, .enable_depth_write = true,
        },
        .target_info = {
            .color_target_descriptions = &target, .num_color_targets = 1,
            .depth_stencil_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            .has_depth_stencil_target = true,
        },
    });
    SDL_ReleaseGPUShader(device, fs);
    SDL_ReleaseGPUShader(device, vs);
    return mesh->pipeline != NULL;
}

static void release_mesh_gpu(SDL_GPUDevice *device, ns_mesh *mesh)
{
    if (!device) return;
    if (mesh->depth) SDL_ReleaseGPUTexture(device, mesh->depth);
    if (mesh->upload) SDL_ReleaseGPUTransferBuffer(device, mesh->upload);
    if (mesh->index_buffer) SDL_ReleaseGPUBuffer(device, mesh->index_buffer);
    if (mesh->vertex_buffer) SDL_ReleaseGPUBuffer(device, mesh->vertex_buffer);
    if (mesh->pipeline) SDL_ReleaseGPUGraphicsPipeline(device, mesh->pipeline);
    mesh->depth = NULL;
    mesh->upload = NULL;
    mesh->index_buffer = NULL;
    mesh->vertex_buffer = NULL;
    mesh->pipeline = NULL;
}

static void release_mesh(ns_app *app, ns_mesh *mesh)
{
    if (app) {
        if (app->mesh == mesh) app->mesh = NULL;
        release_mesh_gpu(app->device, mesh);
        ns_mesh **link = &app->meshes;
        while (*link && *link != mesh) link = &(*link)->next;
        if (*link) *link = mesh->next;
    }
    SDL_free(mesh->vertices);
    SDL_free(mesh->indices);
    SDL_free(mesh);
}

void ns_meshes_release_pending(ns_app *app)
{
    while (app->pending_meshes) {
        ns_mesh *mesh = app->pending_meshes;
        app->pending_meshes = mesh->pending_next;
        mesh->pending_next = NULL;
        release_mesh(app, mesh);
    }
}

void ns_meshes_invalidate(ns_app *app)
{
    ns_meshes_release_pending(app);
    for (ns_mesh *mesh = app->meshes; mesh; mesh = mesh->next) {
        release_mesh_gpu(app->device, mesh);
        mesh->app = NULL;
    }
    app->meshes = NULL;
    app->mesh = NULL;
}

ns_mesh *ns_mesh_create(ns_app *app)
{
    if (!app || !app->device) {
        SDL_SetError("Expected an initialized app");
        return NULL;
    }
    SDL_GPUDevice *device = app->device;
    ns_mesh *mesh = SDL_calloc(1, sizeof *mesh);
    if (!mesh) return NULL;
    mesh->app = app;
    mesh->version = 1;
    mesh->next = app->meshes;
    app->meshes = mesh;
    mesh->vertices = SDL_calloc(NS_MESH_MAX_VERTICES, sizeof *mesh->vertices);
    mesh->indices = SDL_calloc(NS_MESH_MAX_INDICES, sizeof *mesh->indices);
    if (!mesh->vertices || !mesh->indices) goto failed;
    if (!create_pipeline(mesh, app)) goto failed;
    mesh->vertex_buffer = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ, .size = MESH_VERTEX_BYTES,
    });
    mesh->index_buffer = SDL_CreateGPUBuffer(device, &(SDL_GPUBufferCreateInfo){
        .usage = SDL_GPU_BUFFERUSAGE_INDEX, .size = MESH_INDEX_BYTES,
    });
    mesh->upload = SDL_CreateGPUTransferBuffer(device, &(SDL_GPUTransferBufferCreateInfo){
        .usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD,
        .size = MESH_VERTEX_BYTES + MESH_INDEX_BYTES,
    });
    if (!mesh->vertex_buffer || !mesh->index_buffer || !mesh->upload) goto failed;
    return mesh;
failed:
    release_mesh(app, mesh);
    return NULL;
}

void ns_mesh_destroy(ns_app *app, ns_mesh *mesh)
{
    if (!mesh) return;
    ns_app *owner = mesh->app;
    if (app && owner && app != owner) {
        SDL_SetError("Mesh belongs to a different app");
        return;
    }
    if (!owner) {
        SDL_free(mesh->vertices);
        SDL_free(mesh->indices);
        SDL_free(mesh);
        return;
    }
    if (owner->in_frame) {
        if (mesh->pending_destroy) return;
        mesh->pending_destroy = true;
        mesh->pending_next = owner->pending_meshes;
        owner->pending_meshes = mesh;
        return;
    }
    release_mesh(owner, mesh);
}

ns_status ns_mesh_draw(ns_app *app, ns_mesh *mesh, const ns_mesh_scene *scene)
{
    if (!app || (mesh && (!app->in_frame || !scene || mesh->app != app || mesh->pending_destroy))) {
        SDL_SetError("Expected an open frame, valid mesh and scene");
        return NS_ERROR;
    }
    app->mesh = mesh;
    if (mesh) app->mesh_scene = *scene;
    return NS_OK;
}

uint64_t ns_mesh_fingerprint(const ns_app *app)
{
    if (!ns_mesh_active(app)) return 0;
    const ns_mesh *mesh = app->mesh;
    uint64_t h = UINT64_C(14695981039346656037);
    const uint64_t prime = UINT64_C(1099511628211);
    h = (h ^ (uintptr_t)mesh) * prime;
    h = (h ^ mesh->version) * prime;
    h = (h ^ mesh->index_count) * prime;
    const uint8_t *p = (const uint8_t *)&app->mesh_scene;
    for (size_t i = 0; i < sizeof app->mesh_scene; i += sizeof(uint32_t)) {
        uint32_t w;
        memcpy(&w, p + i, sizeof w);
        h = (h ^ w) * prime;
    }
    return h ? h : 1;
}

bool ns_mesh_active(const ns_app *app)
{
    return app && app->mesh && app->mesh->index_count != 0;
}

bool ns_mesh_upload(ns_app *app, SDL_GPUCommandBuffer *cmd, uint32_t width, uint32_t height)
{
    ns_mesh *mesh = app->mesh;
    SDL_GPUDevice *device = app->device;
    if (!mesh->depth || mesh->depth_width != width || mesh->depth_height != height) {
        if (mesh->depth) SDL_ReleaseGPUTexture(device, mesh->depth);
        mesh->depth = SDL_CreateGPUTexture(device, &(SDL_GPUTextureCreateInfo){
            .type = SDL_GPU_TEXTURETYPE_2D, .format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT,
            .usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET,
            .width = width, .height = height, .layer_count_or_depth = 1, .num_levels = 1,
            .sample_count = SDL_GPU_SAMPLECOUNT_1,
        });
        if (!mesh->depth) return false;
        mesh->depth_width = width;
        mesh->depth_height = height;
    }
    uint32_t vertex_bytes = mesh->vertex_count * (uint32_t)sizeof *mesh->vertices;
    uint32_t index_bytes = mesh->index_count * (uint32_t)sizeof *mesh->indices;
    uint8_t *mapped = SDL_MapGPUTransferBuffer(device, mesh->upload, true);
    if (!mapped) return false;
    memcpy(mapped, mesh->vertices, vertex_bytes);
    memcpy(mapped + vertex_bytes, mesh->indices, index_bytes);
    SDL_UnmapGPUTransferBuffer(device, mesh->upload);
    SDL_GPUCopyPass *pass = SDL_BeginGPUCopyPass(cmd);
    if (!pass) return false;
    const SDL_GPUTransferBufferLocation src = { .transfer_buffer = mesh->upload };
    const SDL_GPUTransferBufferLocation index_src = {
        .transfer_buffer = mesh->upload, .offset = vertex_bytes,
    };
    const SDL_GPUBufferRegion vertices = { .buffer = mesh->vertex_buffer, .size = vertex_bytes };
    const SDL_GPUBufferRegion indices = { .buffer = mesh->index_buffer, .size = index_bytes };
    SDL_UploadToGPUBuffer(pass, &src, &vertices, true);
    SDL_UploadToGPUBuffer(pass, &index_src, &indices, true);
    SDL_EndGPUCopyPass(pass);
    return true;
}

SDL_GPUTexture *ns_mesh_depth(const ns_app *app)
{
    return app->mesh ? app->mesh->depth : NULL;
}

void ns_mesh_record(ns_app *app, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *render)
{
    const ns_mesh *mesh = app->mesh;
    float pc[24] = {0};
    memcpy(pc, app->mesh_scene.view_projection, 64);
    memcpy(pc + 16, app->mesh_scene.params, 16);
    float light_len2 = pc[17]*pc[17] + pc[18]*pc[18] + pc[19]*pc[19];
    if (!isfinite(light_len2) || !(light_len2 > 0.0f)) {
        pc[17] = 0.0f; pc[18] = 1.0f; pc[19] = 0.0f;
    }
    pc[20] = app->color.luminance_scale;
    SDL_PushGPUVertexUniformData(cmd, 0, pc, sizeof pc);
    SDL_BindGPUGraphicsPipeline(render, mesh->pipeline);
    SDL_GPUBuffer *storage[] = {mesh->vertex_buffer};
    SDL_BindGPUVertexStorageBuffers(render, 0, storage, 1);
    const SDL_GPUBufferBinding indices = { .buffer = mesh->index_buffer };
    SDL_BindGPUIndexBuffer(render, &indices, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    SDL_DrawGPUIndexedPrimitives(render, mesh->index_count, 1, 0, 0, 0);
}
