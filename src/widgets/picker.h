#ifndef NS_WIDGETS_PICKER_H
#define NS_WIDGETS_PICKER_H
#include "widgets/draw.h"
typedef struct { uint32_t index; int32_t score; } ranked;
struct ns_picker {
    uint32_t options;
    ns_textfield query;
    ranked *ranks;
    size_t count, capacity;
    uint64_t generation;
    const void *entries_seen;
    size_t entries_seen_count;
    bool dirty;
    size_t selected, hovered;
    bool has_hover;
    ns_scroll scroll;
};

#endif
