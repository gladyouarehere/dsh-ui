#include "nitrostack.h"

#include <SDL3/SDL_error.h>
#include <limits.h>
#include <stdbool.h>
#include <string.h>

static bool decimal(const char **text, uint64_t *result)
{
    const char *p = *text;
    uint64_t n = 0;
    if (*p < '0' || *p > '9') return false;
    do {
        unsigned digit = (unsigned)(*p++ - '0');
        if (n > (UINT64_MAX - digit) / 10) return false;
        n = n * 10 + digit;
    } while (*p >= '0' && *p <= '9');
    *result = n;
    *text = p;
    return true;
}

ns_status ns_args_parse(int argc, const char *const *argv, ns_app_options *opts)
{
    if (!opts || argc < 0 || (argc && !argv)) {
        SDL_SetError("Invalid argument vector or options");
        return NS_ERROR;
    }
    ns_app_options parsed = *opts;
    for (int i = 1; i < argc; ++i) {
        const char *flag = argv[i];
        if (!flag) {
            SDL_SetError("Missing argument at index %d", i);
            return NS_ERROR;
        }
        const char *value = ++i < argc ? argv[i] : NULL;
        if (!value || !*value) {
            SDL_SetError("Expected a value for %s", flag);
            return NS_ERROR;
        }
        if (strcmp(flag, "--window") == 0) {
            uint64_t w, h;
            if (!decimal(&value, &w) || *value++ != 'x' || !decimal(&value, &h) || *value ||
                w == 0 || h == 0 || w > INT_MAX || h > INT_MAX) {
                SDL_SetError("Expected --window WIDTHxHEIGHT with positive int dimensions");
                return NS_ERROR;
            }
            parsed.width = (uint32_t)w;
            parsed.height = (uint32_t)h;
        } else if (strcmp(flag, "--frames") == 0) {
            if (!decimal(&value, &parsed.frames) || *value || !parsed.frames) {
                SDL_SetError("Expected --frames to be a positive integer");
                return NS_ERROR;
            }
        } else if (strcmp(flag, "--capture-frame") == 0) {
            if (!decimal(&value, &parsed.capture_frame) || *value || parsed.capture_frame == UINT64_MAX) {
                SDL_SetError("Expected --capture-frame to be an index below UINT64_MAX");
                return NS_ERROR;
            }
        } else if (strcmp(flag, "--capture") == 0 || strcmp(flag, "--font") == 0 ||
                   strcmp(flag, "--script") == 0) {
            ns_string *text = strcmp(flag, "--font") == 0 ? &parsed.font_path :
                              strcmp(flag, "--script") == 0 ? &parsed.script : &parsed.capture_path;
            *text = (ns_string){(const uint8_t *)value, strlen(value)};
        } else {
            SDL_SetError("Unknown option: %s", flag);
            return NS_ERROR;
        }
    }
    *opts = parsed;
    return NS_OK;
}
