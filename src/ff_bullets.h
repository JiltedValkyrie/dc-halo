/* FIREFIGHT's bigger, easier to see bullets (Halo: DCE DEPARTURE, FIREFIGHT / OUTPOST only; the campaign draws them as before). OpenCE draws a projectile's own model, light and contrail
 * at the object's size (a 0.012 wu needle, a 0.03 wu rocket head, a bolt 0.028 wu wide) and has no mode that enlarges them; on a 640x480 Dreamcast picture at the arena's 10 to 30 wu
 * fights those are one or two pixels, an actor's plain bullet is not drawn at all (render class 0) and the player's pistol and shotgun leave no tracer (only a projectile with a
 * contrail does), so the player's playtest said "I can't see when the enemies are shooting". The numbers of the enlarged look, one place, host tested (tests/ff_bullets_test.c):
 *   - every projectile streak (plasma bolts, rockets, needles, the tracer-class shells, an actor's bullet) is FFB_SIZE_K times wider and FFB_TAIL_K times longer, with a white core;
 *   - a minimum width on the screen (FFB_MIN_PX half width, in output pixels) so a far bullet is still a visible line;
 *   - every hitscan shot (the player's, the bots', a vehicle gun's) draws a tracer, 2.4 wu long and 0.12 s, an enemy's in orange-red and a friend's in yellow;
 *   - the white core is drawn only while the frame has vertices to spare (FFB_CORE_VERTS), so a busy frame loses the core before it loses the world. */
#ifndef DCE_FF_BULLETS_H
#define DCE_FF_BULLETS_H

#include <stdint.h>

#define FFB_SIZE_K 2.5f              /* streak width x (the streak's own size in wu: bolt 0.028, needle 0.012, rocket 0.03) */
#define FFB_TAIL_K 2.0f              /* streak length x (the tail is min(speed * 0.6, 0.9) wu in the campaign) */
#define FFB_MIN_PX 2.2f              /* half width in output pixels, at least (the campaign's is 0.6) */
#define FFB_CORE_K 0.35f             /* the core's width / the streak's */
#define FFB_CORE_VERTS 400           /* the core is drawn while more than this many vertices are left in the frame's list */
#define FFB_TRACER_LIFE 0.12f        /* seconds a tracer lasts (campaign 0.07) */
#define FFB_TRACER_SEG 2.4f          /* wu of the tracer's bright segment (campaign 1.2) */
#define FFB_TRACER_SIZE 0.035f       /* its width in wu (campaign 0.012) */
#define FFB_FRIEND_RGB 0xffffe0a0u   /* warm yellow: the player's, the bots' and the vehicles' of the player's side */
#define FFB_ENEMY_RGB 0xffff6a40u    /* orange-red: an enemy's bullet */
#define FFB_CORE_RGB 0xffffffffu

static inline float ffb_size(float base) { return base * FFB_SIZE_K; }
static inline float ffb_tail_scale(float campaign_tail) { return campaign_tail * FFB_TAIL_K; }   /* campaign_tail: wu */
static inline float ffb_core_size(float base) { return ffb_size(base) * FFB_CORE_K; }
static inline uint32_t ffb_color(int hostile_to_player) { return hostile_to_player ? FFB_ENEMY_RGB : FFB_FRIEND_RGB; }
/* the streak tail length of a projectile with speed `speed` (wu / tick) in the campaign and in FIREFIGHT, wu (shared with level.c draw_projectiles) */
static inline float ffb_campaign_tail(float speed) { float t = speed * 0.6f; return t < 0.9f ? t : 0.9f; }

#endif
