/* placement_lod.h: the dce-map-editor per-instance detail choice applied to one draw decision of src/level.c draw_models.
 *
 * Dreamcast departure (docs/PERF_NOTES.md "Per-instance detail for every model", user decision 2026-10-19). OpenCE picks a
 * model's level of detail from its projected size alone (models.c:1046-1050, render_objects.c object_get_level_of_detail_pixels).
 * The port also lowers models for its vertex budget: impostor_choose (projected size, the object share of the list, LOD pressure,
 * VIDEO MORE always_far), the far scenery LOD line, vehicle_lod, and the character LOD rule (a character past ACTOR_LOW_DISTANCE or
 * over the triangle line). The editor lets the user pin one instance of any model (profile 'lod'; .pl byte 29 bits 2-3, OP_LOD,
 * campaign spawn flags bits 1-2 -> placement_t.lod):
 *   AUTO  exactly the port's rules: the character LOD rule for characters, nothing more for the other models
 *   HIGH  a far mesh those rules chose becomes the near mesh again, unless the object share of the list is spent (list_full:
 *         the cap keep_far and shooters live under), so 'high' can never draw past the vertex budget
 *   LOW   a near mesh becomes the far mesh
 * Cards and 'nothing' are never changed: the representation choice decides cards, the budget decides drops. Hero models
 * (HERO_MODELS) and, while a cinematic plays, movie stars are exempt (OpenCE draws a movie star at its highest LOD,
 * render_objects.c:454-469). The LOD values equal src/level.c PLACEMENT_LOD_AUTO / _HIGH / _LOW. */
#ifndef PLACEMENT_LOD_H
#define PLACEMENT_LOD_H

#include "impostor.h"

enum { PLOD_AUTO = 0, PLOD_HIGH = 1, PLOD_LOW = 2 };

typedef struct {
    int mode;        /* IMPOSTOR_DRAW_* the port's size / budget rules chose (impostor_choose, vehicle_lod, far scenery line) */
    int lod;         /* placement_t.lod: PLOD_* (anything else reads as AUTO) */
    int exempt;      /* a hero model, or a movie star while a cinematic plays: never changed */
    int character;   /* model_t.character: the character LOD rule applies in AUTO */
    int auto_low;    /* that rule's trigger: past ACTOR_LOW_DISTANCE, or the frame over the character triangle line */
    int list_full;   /* the object share of the opaque list is spent: HIGH cannot bring a near mesh back */
} placement_lod_in_t;

static inline int placement_lod_mode(const placement_lod_in_t *in) {
    if (in->exempt) return in->mode;
    switch (in->lod) {
    case PLOD_LOW:
        return in->mode == IMPOSTOR_DRAW_NEAR ? IMPOSTOR_DRAW_FAR : in->mode;
    case PLOD_HIGH:
        return in->mode == IMPOSTOR_DRAW_FAR && !in->list_full ? IMPOSTOR_DRAW_NEAR : in->mode;
    default:   /* AUTO: the character LOD rule, unchanged */
        return in->mode == IMPOSTOR_DRAW_NEAR && in->character && in->auto_low ? IMPOSTOR_DRAW_FAR : in->mode;
    }
}

#endif
