#include "nitrostack.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

enum { FRAMES = 30, CAPTURE_FRAME = 10 };

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: %s CAPTURE.png\n", argv[0]);
        return 2;
    }
    ns_app_options options;
    ns_app_options_init(&options);
    options.title = (ns_string){(const uint8_t *)"Image smoke", 11};
    options.app_id = (ns_string){(const uint8_t *)"nitrostack-image-smoke", 22};
    options.width = 128;
    options.height = 128;
    options.frames = FRAMES;
    options.capture_frame = CAPTURE_FRAME;
    options.capture_path = (ns_string){(const uint8_t *)argv[1], strlen(argv[1])};
    ns_app *app = ns_app_create(&options);
    if (!app) {
        fprintf(stderr, "image smoke: %s\n", ns_last_error(NULL));
        return 1;
    }
    const uint8_t rgba[] = {255, 0, 0, 255, 0, 255, 0, 255,
                            0, 0, 255, 255, 255, 255, 255, 255};
    ns_image *image = ns_image_create(app, 2, 2, rgba);
    ns_image *blank = ns_image_create(app, 1, 1, NULL);
    int result = 0;
    if (!image || !blank) goto fail;
    for (uint64_t n = 0; n < (uint64_t)FRAMES; ++n) {
        ns_frame frame;
        if (ns_frame_begin(app, &frame) != NS_OK) goto fail;
        if (ns_image_draw(app, image,
                          &(ns_rect){0, 0, (float)frame.width, (float)frame.height}, NULL) != NS_OK)
            goto fail;
        if (!n) {
            if (ns_image_draw(app, blank, &(ns_rect){0, 0, (float)frame.width / 2,
                                                    (float)frame.height / 2}, NULL) != NS_OK)
                goto fail;
            ns_image_destroy(app, blank); /* the queued draw outlives the handle */
            blank = NULL;
        }
        uint64_t submitted;
        if (ns_frame_end(app, &submitted) != NS_OK) goto fail;
    }
    goto done;
fail:
    fprintf(stderr, "image smoke: %s\n", ns_last_error(app));
    result = 1;
done:
    if (blank) ns_image_destroy(app, blank);
    if (image) ns_image_destroy(app, image);
    ns_app_destroy(app);
    return result;
}
