#ifndef VIDEO_COSTS_H
#define VIDEO_COSTS_H

#include <stdint.h>
#include "menu.h"

/* What a VIDEO option costs, as three small pips on the card (CPU, GPU, VRAM), each 0..4 for the CURRENT value, RELATIVE to the row's own values (0 = free, 4 =
 * the dearest value of that row; two rows' pips are not comparable). -1 = this row has no honest figure for that resource: the card draws a dash. Rows that are not
 * listed (QUALITY, SCREEN SHAPE, HUD MARGIN, RESTORE DEFAULTS, CHEST MOTION, FLASHLIGHT ON OBJECTS, ARMOUR DETAIL: no number exists for them) show no pips.
 * Approximate on purpose: the card says "relative cost, estimated from measurements". The table, and where every row's figures come from, is video_costs.c. */
typedef struct { int8_t cpu, gpu, vram; } video_cost_t;

int video_cost_values(video_row_id_t row);                                   /* how many values the row has a figure for, 0 = the row shows no pips */
int video_cost_value(video_row_id_t row, int value, video_cost_t *cost);     /* the figure of one stored value; 0 when out of range */
int video_cost_of(const video_t *video, video_row_id_t row, video_cost_t *cost);   /* the figure of the current value; 0 = no pips */
const char *video_cost_source(video_row_id_t row);                           /* where the figures come from: a README row, a PERF_NOTES line, or "estimate" */
#define VIDEO_COST_CAPTION "Relative cost, estimated from measurements."

#endif
