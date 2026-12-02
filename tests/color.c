#include "check.h"
#include <math.h>

static float eotf(uint8_t byte)
{
    float s = byte / 255.0f;
    return s < 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}

static bool near(float a, float b)
{
    return fabsf(a - b) <= 2e-6f;
}

int test_color(void)
{
    ns_color_options options;
    ns_color_options_init(&options);
    CHECK(options.hdr == NS_HDR_OFF);
    CHECK(near(options.sdr_white_nits, NS_SDR_WHITE_DEFAULT_NITS));
    ns_color background;
    CHECK(ns_theme_color(NS_THEME_BACKGROUND, &background) == NS_OK);
    CHECK(options.clear_color.r == background.r && options.clear_color.g == background.g &&
          options.clear_color.b == background.b && options.clear_color.a == background.a);

    float clear[4];
    CHECK(ns_color_clear_linear(&options, 0, clear) == NS_OK);
    CHECK(near(clear[0], eotf(background.r)));
    CHECK(near(clear[1], eotf(background.g)));
    CHECK(near(clear[2], eotf(background.b)));
    CHECK(near(clear[0], 0.008568126f)); /* the pre-configurable theme clear */
    CHECK(near(clear[3], 1.0f));

    ns_color_options hdr = options;
    hdr.hdr = NS_HDR_AUTO;
    hdr.clear_color = (ns_color){255, 255, 255, 128};
    CHECK(ns_color_clear_linear(&hdr, 1, clear) == NS_OK);
    CHECK(near(clear[0], NS_SDR_WHITE_DEFAULT_NITS / NS_SCRGB_REFERENCE_NITS));
    CHECK(near(clear[3], 128.0f / 255.0f));
    /* SDR output never rescales, regardless of the requested white level. */
    hdr.sdr_white_nits = 400.0f;
    CHECK(ns_color_clear_linear(&hdr, 0, clear) == NS_OK);
    CHECK(near(clear[0], 1.0f));

    CHECK(near(ns_color_luminance_scale(0, 203.0f), 1.0f));
    CHECK(near(ns_color_luminance_scale(1, 203.0f), 2.5375f));
    CHECK(near(ns_color_luminance_scale(1, 400.0f), 5.0f));
    CHECK(near(ns_color_luminance_scale(1, NAN), 1.0f));
    CHECK(near(ns_color_luminance_scale(1, INFINITY), 1.0f));
    CHECK(near(ns_color_srgb_to_linear(0), 0.0f));
    CHECK(near(ns_color_srgb_to_linear(255), 1.0f));
    CHECK(near(ns_color_srgb_to_linear(128), eotf(128)));

    uint32_t negotiated = 9;
    CHECK(ns_color_negotiate(NS_HDR_OFF, 1, &negotiated) == NS_OK && negotiated == 0);
    CHECK(ns_color_negotiate(NS_HDR_AUTO, 1, &negotiated) == NS_OK && negotiated == 1);
    CHECK(ns_color_negotiate(NS_HDR_AUTO, 0, &negotiated) == NS_OK && negotiated == 0);
    CHECK(ns_color_negotiate(NS_HDR_REQUIRED, 1, &negotiated) == NS_OK && negotiated == 1);
    CHECK(ns_color_negotiate(NS_HDR_REQUIRED, 0, &negotiated) == NS_ERROR);
    CHECK(ns_color_negotiate(NS_HDR_REQUIRED, 1, NULL) == NS_ERROR);
    CHECK(ns_color_negotiate(99, 1, &negotiated) == NS_ERROR);

    ns_color_options bad = options;
    bad.hdr = 99;
    CHECK(ns_color_options_check(&bad) == NS_ERROR);
    bad = options;
    bad.sdr_white_nits = -1.0f;
    CHECK(ns_color_options_check(&bad) == NS_ERROR);
    bad.sdr_white_nits = INFINITY;
    CHECK(ns_color_options_check(&bad) == NS_ERROR);
    CHECK(ns_color_options_check(NULL) == NS_ERROR);

    ns_color_options zero = {0};
    CHECK(ns_color_options_check(&zero) == NS_OK);
    CHECK(ns_color_clear_linear(&zero, 0, clear) == NS_OK);
    CHECK(near(clear[0], 0.008568126f));
    CHECK(near(zero.sdr_white_nits, 0.0f)); /* success never mutates caller options */

    /* Invalid color options are rejected before any window or device exists. */
    ns_app_options app_options;
    ns_app_options_init(&app_options);
    bad = options;
    bad.sdr_white_nits = NAN;
    CHECK(ns_app_create_color(&app_options, &bad) == NULL);
    bad = options;
    bad.hdr = 99;
    CHECK(ns_app_create_color(&app_options, &bad) == NULL);
    return 0;
}
