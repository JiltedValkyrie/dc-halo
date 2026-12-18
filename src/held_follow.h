/* The held weapons of a body that drew no opaque triangle, kept until its translucent pass.
 *
 * A body drawn in the opaque pass with no opaque triangle may still draw translucent
 * triangles in the same frame. Its weapons stay on this list and are hidden at the start of
 * draw_cards only when the translucent pass drew nothing for that body. Each entry records
 * the placement and the held_cards range [from, to) it captured. */
#ifndef DCE_HELD_FOLLOW_H
#define DCE_HELD_FOLLOW_H

#include <stdint.h>

/* GP_MAX_ACTORS (32) plus FFA_BOTS (3), with room. A full list hides the weapons at once. */
#define HELD_FOLLOW_MAX 40u

typedef struct {
    uint32_t placement;
    uint16_t from;
    uint16_t to;
} held_follow_entry_t;

typedef struct {
    uint32_t count;
    held_follow_entry_t entry[HELD_FOLLOW_MAX];
} held_follow_t;

/* Adds the weapons [from, to) of a body to the list. Returns 0 when the list is full, and
 * the caller hides them at once. */
static inline int held_follow_add(held_follow_t *f, uint32_t placement, uint32_t from,
                                  uint32_t to) {
    if (f->count >= HELD_FOLLOW_MAX)
        return 0;
    f->entry[f->count].placement = placement;
    f->entry[f->count].from = (uint16_t)from;
    f->entry[f->count].to = (uint16_t)to;
    f->count++;
    return 1;
}

/* The body drew translucent triangles: its entry leaves the list and its weapons stay. */
static inline void held_follow_drew(held_follow_t *f, uint32_t placement) {
    uint32_t i;
    for (i = 0; i < f->count; i++) {
        if (f->entry[i].placement == placement) {
            f->count--;
            f->entry[i] = f->entry[f->count];
            return;
        }
    }
}

#endif
