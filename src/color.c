#include "internal.h"
#include <math.h>

void ns_color_options_init(ns_color_options *options)
{
    if (!options) return;
    *options = (ns_color_options){
        .hdr = NS_HDR_OFF, .sdr_white_nits = NS_SDR_WHITE_DEFAULT_NITS
    };
    (void)ns_theme_color(NS_THEME_BACKGROUND, &options->clear_color);
}

ns_status ns_color_options_check(const ns_color_options *options)
{
    if (!options || options->hdr > NS_HDR_REQUIRED ||
        (options->sdr_white_nits &&
         (!isfinite(options->sdr_white_nits) || options->sdr_white_nits <= 0.0f))) {
        SDL_SetError("Invalid HDR request or SDR white level");
        return NS_ERROR;
    }
    return NS_OK;
}

float ns_color_srgb_to_linear(uint8_t encoded)
{
    float s = encoded / 255.0f;
    return s < 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}

float ns_color_luminance_scale(uint32_t hdr, float sdr_white_nits)
{
    if (!hdr || !isfinite(sdr_white_nits) || sdr_white_nits <= 0.0f) return 1.0f;
    return sdr_white_nits / NS_SCRGB_REFERENCE_NITS;
}

ns_status ns_color_clear_linear(const ns_color_options *options, uint32_t hdr, float out[4])
{
    if (!options || !out) {
        SDL_SetError("Expected color options and a clear output");
        return NS_ERROR;
    }
    if (ns_color_options_check(options) != NS_OK) return NS_ERROR;
    ns_color clear = options->clear_color;
    if (!clear.a) (void)ns_theme_color(NS_THEME_BACKGROUND, &clear);
    float nits = options->sdr_white_nits ? options->sdr_white_nits : NS_SDR_WHITE_DEFAULT_NITS;
    float scale = ns_color_luminance_scale(hdr, nits);
    out[0] = ns_color_srgb_to_linear(clear.r) * scale;
    out[1] = ns_color_srgb_to_linear(clear.g) * scale;
    out[2] = ns_color_srgb_to_linear(clear.b) * scale;
    out[3] = clear.a / 255.0f;
    return NS_OK;
}

ns_status ns_color_negotiate(uint32_t request, uint32_t hdr_supported, uint32_t *hdr)
{
    if (!hdr || request > NS_HDR_REQUIRED) {
        SDL_SetError("Invalid HDR request or output");
        return NS_ERROR;
    }
    if (request == NS_HDR_REQUIRED && !hdr_supported) {
        SDL_SetError("HDR output required but the display offers no scRGB HDR swapchain");
        return NS_ERROR;
    }
    *hdr = request != NS_HDR_OFF && !!hdr_supported;
    return NS_OK;
}

ns_status ns_color_output(const ns_app *app, ns_color_info *out)
{
    if (!app || !out) {
        SDL_SetError("Expected an app and color output");
        return NS_ERROR;
    }
    *out = app->color;
    return NS_OK;
}

ns_status ns_color_set_clear(ns_app *app, const ns_color *clear_color)
{
    if (!app || !clear_color) {
        SDL_SetError("Expected an app and clear color");
        return NS_ERROR;
    }
    ns_color_options opts = {
        .hdr = app->color.hdr ? NS_HDR_AUTO : NS_HDR_OFF,
        .sdr_white_nits = app->color.sdr_white_nits,
        .clear_color = *clear_color,
    };
    if (ns_color_clear_linear(&opts, app->color.hdr, app->color.clear_linear) != NS_OK)
        return NS_ERROR;
    app->clear = (SDL_FColor){app->color.clear_linear[0], app->color.clear_linear[1],
        app->color.clear_linear[2], app->color.clear_linear[3]};
    app->last_draw_valid = false;
    return NS_OK;
}
