#ifndef NS_FONT_H
#define NS_FONT_H

#include <stddef.h>
#include <stdint.h>

typedef struct ns_font ns_font;

typedef struct ns_glyph {
    float advance, x0, y0, x1, y1;  /* Font design units, Y up. */
    uint32_t first, count;
} ns_glyph;

typedef struct ns_curve {
    float p0[2], p1[2], p2[2], p3[2];  /* Normalized to the glyph box, Y down. */
    uint32_t degree, pad[3];           /* GLSL uvec4 meta. */
} ns_curve;

/* Only use trusted fonts: structural checks are not a sanitizer for stb_truetype.
   Keep bytes unchanged and alive until destroy. Errors are in SDL_GetError(). */
ns_font *ns_font_create(const uint8_t *bytes, size_t len);
void ns_font_destroy(ns_font *font);
const ns_glyph *ns_font_glyph(const ns_font *font, uint32_t cp);
float ns_font_scale(const ns_font *font, float em_px);
const ns_curve *ns_font_curves(const ns_font *font, uint32_t *count);
/* After GPU upload, free the CPU array without invalidating glyph metrics/indices.
   ns_font_curves then returns NULL and zero. */
void ns_font_discard_curves(ns_font *font);

#endif
