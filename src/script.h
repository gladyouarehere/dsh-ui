#ifndef NS_SCRIPT_H
#define NS_SCRIPT_H
#include "nitrostack.h"
#include <stdbool.h>

typedef struct ns_script_action ns_script_action;
typedef struct {
    char *source;
    ns_script_action *actions;
    size_t count, next, offset;
} ns_script;

/* Initialize a zeroed script; parsed data does not borrow the input. */
bool ns_script_init(ns_script *script, const ns_string *spec);
void ns_script_free(ns_script *script);
bool ns_script_pending(const ns_script *script);
/* A wait has type 0. Only a resize sets w/h. Text borrows script storage. */
bool ns_script_peek(const ns_script *script, ns_event *event, int *w, int *h);
/* Consume the pending action only after its frame is presented. */
void ns_script_advance(ns_script *script);
#endif
