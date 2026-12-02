#ifndef NITROSTACK_COLOR_H
#define NITROSTACK_COLOR_H
#include "nitrostack.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Mirrors Zig's --hdr off|auto|on. REQUIRED fails app creation rather than
 * silently presenting SDR, so a verification run cannot pass in SDR. */
enum { NS_HDR_OFF = 0, NS_HDR_AUTO, NS_HDR_REQUIRED };
#define NS_SDR_WHITE_DEFAULT_NITS 203.0f
#define NS_SCRGB_REFERENCE_NITS 80.0f

/* sRGB clear color with straight alpha. sdr_white_nits == 0 selects 203;
 * clear_color.a == 0 selects the theme background. */
typedef struct {
    uint32_t hdr;
    float sdr_white_nits;
    ns_color clear_color;
} ns_color_options;

/* What the swapchain actually negotiated. An HDR request the surface did
 * not offer never reads back as HDR output. */
typedef struct {
    uint32_t hdr;              /* 0 SDR, 1 scRGB HDR */
    uint32_t composition;      /* SDL_GPU_SWAPCHAINCOMPOSITION_* */
    float sdr_white_nits;
    float luminance_scale;     /* 1 in SDR, nits / 80 in HDR */
    float clear_linear[4];     /* the exact attachment clear value */
} ns_color_info;

NS_API void ns_color_options_init(ns_color_options *options);
NS_API ns_status ns_color_options_check(const ns_color_options *options);
NS_API float ns_color_srgb_to_linear(uint8_t encoded);
NS_API float ns_color_luminance_scale(uint32_t hdr, float sdr_white_nits);
/* Pass the negotiated 0/1 HDR state, never NS_HDR_AUTO. */
NS_API ns_status ns_color_clear_linear(const ns_color_options *options, uint32_t hdr, float out[4]);
NS_API ns_status ns_color_negotiate(uint32_t request, uint32_t hdr_supported, uint32_t *hdr);
NS_API ns_app *ns_app_create_color(const ns_app_options *options, const ns_color_options *color);
NS_API ns_status ns_color_output(const ns_app *app, ns_color_info *out);
/* Update the window clear color live (sRGB, straight alpha; a == 0 uses NS_THEME_BACKGROUND). */
NS_API ns_status ns_color_set_clear(ns_app *app, const ns_color *clear_color);

#ifdef __cplusplus
}
#endif
#endif
