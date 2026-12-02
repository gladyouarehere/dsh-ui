#define _GNU_SOURCE 1
#include "script.h"
#include "utf8.h"
#include <SDL3/SDL.h>
#include <float.h>
#include <limits.h>
#include <locale.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct ns_script_action {
    ns_event event;
    uint32_t frames; /* zero for text; otherwise the number of presentations */
    int width, height;
};

typedef struct {
    float x, y;
    locale_t numeric;
} parser;

static bool digit(char c)
{
    return c >= '0' && c <= '9';
}

static bool decimal(const char *s, uint32_t max, uint32_t *out)
{
    bool negative = *s == '-';
    if (*s == '+' || negative) ++s;
    if (!digit(*s)) return false;
    uint32_t n = 0;
    for (; *s; ++s) {
        if (*s == '_' && s[1]) continue;
        if (!digit(*s)) return false;
        unsigned d = (unsigned)(*s - '0');
        if (n > (max - d) / 10) return false;
        n = 10 * n + d;
    }
    if (negative && n) return false;
    *out = n;
    return true;
}

static bool coord_digit(char c, bool hex)
{
    return digit(c) || (hex && ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')));
}

static bool coordinate(char *s, float *out, locale_t numeric)
{
    const char *start = s + (*s == '+' || *s == '-');
    if (!digit(*start) && *start != '.') return false;
    bool hex = start[0] == '0' && (start[1] == 'x' || start[1] == 'X');
    if (hex) start += 2;
    char *write = s;
    for (char *p = s; *p; ++p) {
        if (*p != '_') *write++ = *p;
        else if (p <= start || !coord_digit(p[-1], hex) || !coord_digit(p[1], hex))
            return false;
    }
    *write = 0;
    char *end;
    float n = strtof_l(s, &end, numeric);
    if (end == s || *end || !isfinite(n)) return false;
    *out = n;
    return true;
}

static bool coordinates(char *s, float *values, size_t count, locale_t numeric)
{
    for (size_t i = 0; i < count; ++i) {
        char *sep = strchr(s, ',');
        if ((i + 1 < count) != (sep != NULL)) return false;
        if (sep) *sep = 0;
        if (!coordinate(s, &values[i], numeric)) return false;
        if (sep) s = sep + 1;
    }
    return true;
}

static bool chord(const char *s, ns_event *event)
{
    uint32_t mod = 0, key = 0;
    for (; s[0] && s[1] == '-'; s += 2) {
        switch (*s) {
        case 'C': mod |= SDL_KMOD_LCTRL; break;
        case 'M': case 'A': mod |= SDL_KMOD_LALT; break;
        case 'S': mod |= SDL_KMOD_LSHIFT; break;
        default: return false;
        }
    }
    if (s[0] && !s[1]) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') {
            mod |= SDL_KMOD_LSHIFT;
            key = (uint32_t)(c + ('a' - 'A'));
        } else if ((c >= 'a' && c <= 'z') || digit(c) || strchr("=-\\[].,", c)) {
            key = (uint32_t)c;
        }
    } else {
        static const struct { const char *name; uint32_t key, mod; } names[] = {
            {"f12", SDLK_F12, 0}, {"enter", SDLK_RETURN, 0}, {"escape", SDLK_ESCAPE, 0},
            {"tab", SDLK_TAB, 0}, {"backspace", SDLK_BACKSPACE, 0}, {"delete", SDLK_DELETE, 0},
            {"space", SDLK_SPACE, 0}, {"up", SDLK_UP, 0}, {"down", SDLK_DOWN, 0},
            {"left", SDLK_LEFT, 0}, {"right", SDLK_RIGHT, 0}, {"home", SDLK_HOME, 0}, {"end", SDLK_END, 0},
            {"pageup", SDLK_PAGEUP, 0}, {"pagedown", SDLK_PAGEDOWN, 0},
            {"plus", SDLK_EQUALS, 0}, {"minus", SDLK_MINUS, 0}, {"hyphen", SDLK_MINUS, 0},
            {"backslash", SDLK_BACKSLASH, 0}, {"pipe", SDLK_BACKSLASH, SDL_KMOD_LSHIFT},
        };
        for (size_t i = 0; i < sizeof(names) / sizeof(*names); ++i) {
            if (strcmp(s, names[i].name) != 0) continue;
            key = names[i].key;
            mod |= names[i].mod;
            break;
        }
    }
    if (!key) return false;
    *event = (ns_event){ .type = NS_KEY_DOWN, .key = key, .mod = mod };
    return true;
}

static float delta(float to, float from)
{
    double n = (double)to - from;
    return n > FLT_MAX ? FLT_MAX : n < -FLT_MAX ? -FLT_MAX : (float)n;
}

static bool parse_token(char *token, size_t len, ns_script_action *action, parser *p)
{
    if (len >= 5 && memcmp(token, "type:", 5) == 0) {
        const uint8_t *text = (const uint8_t *)token + 5;
        size_t remaining = len - 5;
        action->event = (ns_event){ .type = NS_TEXT, .text = { text, remaining } };
        while (remaining) if (ns_utf8_next(&text, &remaining) == UINT32_MAX) return false;
        return true;
    }
    if (memchr(token, 0, len)) return false;
    action->frames = 1;
    char *arg = strchr(token, ':');
    if (!arg) return strcmp(token, "wait") == 0 || chord(token, &action->event);
    *arg++ = 0;
    if (strcmp(token, "wait") == 0) return decimal(arg, UINT32_MAX, &action->frames);
    if (strcmp(token, "resize") == 0) {
        char *sep = strchr(arg, 'x');
        if (!sep) return false;
        *sep = 0;
        uint32_t w, h;
        if (!decimal(arg, INT_MAX, &w) || !decimal(sep + 1, INT_MAX, &h) || !w || !h) return false;
        action->event.type = NS_RESIZE;
        action->width = (int)w;
        action->height = (int)h;
        return true;
    }
    static const struct {
        const char *name;
        uint32_t type, button, frames, mod;
    } pointers[] = {
        {"click", NS_BUTTON_DOWN, SDL_BUTTON_LEFT, 2, 0},
        {"dclick", NS_BUTTON_DOWN, SDL_BUTTON_LEFT, 2, 0},
        {"rightclick", NS_BUTTON_DOWN, SDL_BUTTON_RIGHT, 2, 0},
        {"down", NS_BUTTON_DOWN, SDL_BUTTON_LEFT, 1, 0},
        {"up", NS_BUTTON_UP, SDL_BUTTON_LEFT, 1, 0},
        {"move", NS_MOTION, 0, 1, 0},
        {"wheel", NS_WHEEL, 0, 1, 0},
        {"C-wheel", NS_WHEEL, 0, 1, SDL_KMOD_LCTRL},
    };
    for (size_t i = 0; i < sizeof(pointers) / sizeof(*pointers); ++i) {
        if (strcmp(token, pointers[i].name) != 0) continue;
        uint32_t type = pointers[i].type;
        float v[4] = {0};
        if (!coordinates(arg, v, type == NS_WHEEL ? 4 : 2, p->numeric)) return false;
        float dx = v[2], dy = v[3];
        if (type == NS_MOTION) {
            dx = delta(v[0], p->x);
            dy = delta(v[1], p->y);
        }
        p->x = v[0];
        p->y = v[1];
        action->event = (ns_event){ .type = type, .button = pointers[i].button,
                                    .mod = pointers[i].mod, .x = v[0], .y = v[1], .dx = dx, .dy = dy };
        action->frames = pointers[i].frames;
        return true;
    }
    return false;
}

bool ns_script_init(ns_script *script, const ns_string *spec)
{
    if (!spec->len) return true;
    if (!spec->data) return SDL_SetError("Expected a script byte slice");
    if (spec->len >= PTRDIFF_MAX) return SDL_OutOfMemory();
    /* A caller's LC_NUMERIC must not change the syntax of a recorded script. */
    parser p = { .numeric = newlocale(LC_NUMERIC_MASK, "C", (locale_t)0) };
    if (!p.numeric) return SDL_SetError("Could not create C numeric locale for script");
    ns_script parsed = { .source = SDL_malloc(spec->len + 1) };
    if (!parsed.source) goto oom;
    memcpy(parsed.source, spec->data, spec->len);
    char *end = parsed.source + spec->len;
    *end = 0;
    size_t capacity = 0;
    bool has_text = false;
    for (char *token = parsed.source; token < end;) {
        char *sep = memchr(token, '|', (size_t)(end - token));
        if (!sep) sep = end;
        *sep = 0;
        if (sep != token) {
            ns_script_action action = {0};
            if (!parse_token(token, (size_t)(sep - token), &action, &p)) {
                SDL_SetError("Invalid script token at byte %zu", (size_t)(token - parsed.source));
                goto fail;
            }
            if (action.frames || action.event.text.len) {
                if (parsed.count == capacity) {
                    size_t max = SIZE_MAX / sizeof(*parsed.actions);
                    if (capacity == max) goto oom;
                    capacity = capacity > max / 2 ? max : capacity ? capacity * 2 : 8;
                    ns_script_action *actions = SDL_realloc(parsed.actions, capacity * sizeof(*actions));
                    if (!actions) goto oom;
                    parsed.actions = actions;
                }
                has_text |= action.event.type == NS_TEXT;
                parsed.actions[parsed.count++] = action;
            }
        }
        token = sep + 1;
    }
    if (!has_text) {
        SDL_free(parsed.source);
        parsed.source = NULL;
    }
    freelocale(p.numeric);
    *script = parsed;
    return true;
oom:
    SDL_OutOfMemory();
fail:
    freelocale(p.numeric);
    ns_script_free(&parsed);
    return false;
}

void ns_script_free(ns_script *script)
{
    SDL_free(script->actions);
    SDL_free(script->source);
    *script = (ns_script){0};
}

bool ns_script_pending(const ns_script *script)
{
    return script->next < script->count;
}

bool ns_script_peek(const ns_script *script, ns_event *event, int *w, int *h)
{
    if (!ns_script_pending(script)) return false;
    const ns_script_action *action = &script->actions[script->next];
    *event = action->event;
    switch (event->type) {
    case NS_TEXT:
        event->text.data += script->offset;
        event->text.len = ns_utf8_width(*event->text.data);
        break;
    case NS_BUTTON_DOWN:
        if (script->offset) event->type = NS_BUTTON_UP;
        break;
    case NS_RESIZE:
        if (w) *w = action->width;
        if (h) *h = action->height;
        break;
    }
    return true;
}

void ns_script_advance(ns_script *script)
{
    if (!ns_script_pending(script)) return;
    const ns_script_action *action = &script->actions[script->next];
    if (action->event.type == NS_TEXT) {
        script->offset += ns_utf8_width(action->event.text.data[script->offset]);
        if (script->offset < action->event.text.len) return;
    } else if (++script->offset < action->frames) {
        return;
    }
    ++script->next;
    script->offset = 0;
}
