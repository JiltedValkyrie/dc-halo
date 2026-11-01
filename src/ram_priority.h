/* RAM PRIORITY of the campaign load path (FEATURE_GAPS F68 / F84; her 1:1 rule 2026-10-30: gameplay is never dropped for something we added). OpenCE has no RAM ladder (every tag is loaded or the
 * map fails), so this is a Dreamcast rule: what the game cannot run without (the BSP, the collision, the OpenCE mover, the enemies and the first person rigs) is loaded before, and never made
 * to give way to, an ADDITION (the player's body, far prop meshes, the lamp bake, cross quads, the cards, the shadow proxies); when the heap is short an addition yields (declines, or hands its
 * reservation back: level.c campaign_additions_yield), never a gameplay load.
 *
 * ram_steps lists the load steps in the order level.c load_assets / load_models runs them, with their class. level.c prints one `RAM STEP` row after each (DEBUG INFO VERBOSE and up: the free
 * heap, the largest hole and whether the body's hole is held, under the step's name), so one boot answers the arithmetic. The largest hole is probed with malloc + free, which can
 * coalesce or trim the top chunk: confirm a RAM-edge failure also happens without VERBOSE before trusting a row over the failure. Placement models end at portal_doors_build (every placement
 * bound and reached), the arms and the body follow. tests/test_ram_priority.py pins the order of the rows in level.c to
 * this table, so a new addition cannot land before an essential load without the table (and the reviewer) seeing it. Pure data: no KOS, no PVR. */
#ifndef RAM_PRIORITY_H
#define RAM_PRIORITY_H

typedef enum {
    RAM_STEP_BSP,                /* the BSP geometry and its tables */
    RAM_STEP_PAK_PVS,            /* the map pak, PVS and cones */
    RAM_STEP_MOVER,              /* collision + the OpenCE biped mover: the first load that may be left out, and never is for RAM */
    RAM_STEP_TABLES,             /* object lights, dynamic lights, planar fog, water, attachments, tag index, map.bin */
    RAM_STEP_PLACEMENT_MODELS,   /* every placed model and the weapon / equipment / vehicle loads (enemy graphs included) */
    RAM_STEP_FP_RIGS,            /* the first person hands and gun rigs, after the body's hole went back */
    RAM_STEP_PLAYER_BODY,        /* the player's own body: an addition, loads where it fits */
    RAM_STEP_XFAR_MESHES,        /* far prop meshes */
    RAM_STEP_LAMP_BAKE,          /* the lamps' glow baked into the walls */
    RAM_STEP_CROSS_QUADS,        /* the XFAR tree cross-quads (VRAM and RAM) */
    RAM_STEP_CARDS,              /* model cards and their requests */
    RAM_STEP_SHADOW_PROXIES,     /* the characters' shadow proxies */
    RAM_STEP_COUNT
} ram_step_t;

typedef struct { const char *name; int essential; } ram_step_info_t;   /* essential: the game cannot run without it; else an addition that yields */

static const ram_step_info_t ram_steps[RAM_STEP_COUNT] = {
    [RAM_STEP_BSP] = { "bsp", 1 },
    [RAM_STEP_PAK_PVS] = { "pak/pvs", 1 },
    [RAM_STEP_MOVER] = { "mover", 1 },
    [RAM_STEP_TABLES] = { "tables (mixed: optional light, fog, water tables; the essential tag index and map.bin)", 0 },
    [RAM_STEP_PLACEMENT_MODELS] = { "placement models", 1 },
    [RAM_STEP_FP_RIGS] = { "first person rigs", 1 },
    [RAM_STEP_PLAYER_BODY] = { "player body", 0 },
    [RAM_STEP_XFAR_MESHES] = { "xfar meshes", 0 },
    [RAM_STEP_LAMP_BAKE] = { "lamp bake", 0 },
    [RAM_STEP_CROSS_QUADS] = { "cross quads", 0 },
    [RAM_STEP_CARDS] = { "cards", 0 },
    [RAM_STEP_SHADOW_PROXIES] = { "shadow proxies", 0 },
};

#endif
