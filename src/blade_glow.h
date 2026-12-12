/* The Halo 2 energy sword's glow (multiplayer): the purple streaks along both edges of the
 * blade and the charge sparks near its base. The first person sword model carries a glow
 * record (tools/assets/h2_blade_glow.py); its two sprite sheets go to video memory once by
 * PVR DMA. Each particle is worked out from the fx time alone, so nothing is kept between
 * frames. With no record, no video memory to spare or a failed copy, the sword draws without
 * its glow. */
#ifndef BLADE_GLOW_H
#define BLADE_GLOW_H

#include <stdint.h>
#include <sh4zam/shz_sh4zam.h>

/* One sword being drawn. */
typedef struct {
    const shz_mat3x4_t *node;   /* the blade's node: model space to view space */
    float cx;                   /* view to screen: x = cx + vx / vz * sx, y = cy - vy / vz * sy */
    float cy;
    float sx;
    float sy;
    float near_z;               /* a quad with a corner nearer than this is not drawn */
    float t;                    /* fx time, s */
    uint32_t room;              /* vertices the list can still take */
    uint8_t first_person;
    uint8_t lod;                /* the far model is drawn */
} blade_glow_view_t;

/* The record at byte `at` of a model row (blob, bytes long, 32 B aligned): 1 when it is
 * whole and kept, 0 when it is refused (no glow). */
int blade_glow_load(const uint8_t *blob, uint32_t bytes, uint32_t at);

/* A model row being freed: its record goes, with the sheets sent from it. Prints the
 * glow's vertices and time per frame once. */
void blade_glow_drop(const void *blob);

/* The PVR restarted and its video memory went: the sheets are sent again on the next draw. */
void blade_glow_forget(void);

/* The node the record's points ride, in a skinned sword model. */
unsigned blade_glow_node(void);

/* One sword's glow into the translucent list; the vertices sent. */
uint32_t blade_glow_draw(const blade_glow_view_t *v);

#endif
