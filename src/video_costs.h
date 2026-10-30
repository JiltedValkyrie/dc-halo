#ifndef VIDEO_COSTS_H
#define VIDEO_COSTS_H

#include <stdint.h>
#include "menu.h"

/* What a VIDEO option costs, as three small pips on the card (CPU, GPU, VRAM), each 0..4 for the CURRENT value, RELATIVE to the row's own values (0 = free, 4 =
 * the dearest value of that row; two rows' pips are not comparable). -1 = this row has no honest figure for that resource: the card draws a dash. Rows that are not
 * listed (QUALITY, SCREEN SHAPE, HUD MARGIN, RESTORE DEFAULTS, AGE, FLASHLIGHT ON OBJECTS, ARMOUR DETAIL: no number exists for them) show no pips.
 * Approximate on purpose: the card says "relative estimated costs". The table, and where every row's figures come from, is video_costs.c. */
typedef struct { int8_t cpu, gpu, vram; } video_cost_t;

int video_cost_values(video_row_id_t row);                                   /* how many values the row has a figure for, 0 = the row shows no pips */
int video_cost_value(video_row_id_t row, int value, video_cost_t *cost);     /* the figure of one stored value; 0 when out of range */
int video_cost_of(const video_t *video, video_row_id_t row, video_cost_t *cost);   /* the figure of the current value; 0 = no pips */
/* DYNAMIC rows (DRAW DISTANCE, OBJECT DETAIL) show the pips as a simulated load curve, not the fixed worst case (her ask 2026-10-29): LOW, easing up to MID, a hold, up to HIGH, a
 * short peak, easing back down to LOW, looping every VIP_DYNAMIC_PERIOD_MS. pip_level_dynamic is pure: t_ms -> 0..max_pips (0 at t = 0, max_pips / 2 on the plateau, max_pips at the
 * peak, monotone on each rising and falling segment). video_cost_animate = video_cost_of with the CPU and GPU pips of a DYNAMIC value replaced (VRAM and every other row static). */
#define VIP_DYNAMIC_PERIOD_MS 7000u
int pip_level_dynamic(uint32_t t_ms, int max_pips);
int video_cost_animate(const video_t *video, video_row_id_t row, uint32_t now_ms, video_cost_t *cost);
const char *video_cost_source(video_row_id_t row);                           /* where the figures come from: a README row, a PERF_NOTES line, or "estimate" */
#define VIDEO_COST_CAPTION "Relative estimated costs"

#endif
