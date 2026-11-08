/* FIREFIGHT and OUTPOST DIFFICULTY (docs/archive/outpost/OUTPOST_MISSIONS.md section 3.1, her answers 2026-10-25). Portable, no dependencies (menu.c / menu_draw.c compile on the host without SH4ZAM); host tested by tests/firefight_waves_test.c.
 * DEPARTURE, not OpenCE: OpenCE has no Firefight. The four words are the campaign's (EASY / NORMAL / HEROIC / LEGENDARY), but they do not touch the campaign's difficulty code: they pick a step of
 * firefight_waves.h's one ramp of FF_STEPS steps, and STEP 3 IS EXACTLY TODAY'S TUNING (her answer: "NORMAL is exactly today's tuning"). Free play: step = 3 + offset. A contract: step = stars + offset
 * (the plan's prose: a 3 star contract at NORMAL plays like free play, 1 star two steps easier; its formula line said "stars - 1", which contradicts both and never reaches step 6, so the prose wins and the plan is fixed).
 * Offset EASY -1, NORMAL 0, HEROIC +1, LEGENDARY +2, the step clamped to 0..6 (1 star EASY is step 0, 4 stars LEGENDARY step 6). The armour tier, the base and affinity never change
 * the step (her rule: they make the player stronger, never the stars smaller). */
#ifndef DCE_FIREFIGHT_DIFFICULTY_H
#define DCE_FIREFIGHT_DIFFICULTY_H

enum { FF_DIFF_EASY, FF_DIFF_NORMAL, FF_DIFF_HEROIC, FF_DIFF_LEGENDARY, FF_DIFFS };
static const char *const ff_diff_names[FF_DIFFS] = { "EASY", "NORMAL", "HEROIC", "LEGENDARY" };
#define FF_STEPS 7
#define FF_STEP_TODAY 3           /* the step that is today's tuning, number for number */
#define FF_STARS_MAX 4            /* a contract's fixed rating, 1..4 */

static inline unsigned ff_step_clamp(int s) { return s < 0 ? 0u : s >= FF_STEPS ? (unsigned)(FF_STEPS - 1) : (unsigned)s; }
static inline int ff_diff_offset(unsigned level) { return level >= FF_DIFFS ? FF_DIFF_LEGENDARY - 1 : (int)level - 1; }   /* EASY -1 .. LEGENDARY +2 */
/* free play's step: 2 / 3 / 4 / 5 */
static inline unsigned ff_step_free(unsigned level) { return ff_step_clamp(FF_STEP_TODAY + ff_diff_offset(level)); }
/* a contract's step: its stars (1..4, out of range clamped) plus the offset */
static inline unsigned ff_step_of(unsigned stars, unsigned level) {
    if (stars < 1u) stars = 1u;
    if (stars > FF_STARS_MAX) stars = FF_STARS_MAX;
    return ff_step_clamp((int)stars + ff_diff_offset(level));
}

/* The step's numbers (her answer Q4 2026-10-25: "7 steps, step 3 = today, 0.5x .. 1.5x score"; a first proposal, tuned after a boot). ONE table so the lead tunes it in one place (firefight_waves.h applies it,
 * the FIREFIGHT page's DIFFICULTY card prints it). units: the wave's count x (rounded, at least 1); interval: the gap between bursts x; damage_add: added to ff_wave_damage_scale (the share of the enemies'
 * damage the player takes), kept in [0.25, 1.0]; health: the enemies' body and shield x; reach_shift: the stronger roster entries come as in the wave this many later (clamped to waves 1..10); live_cap:
 * FF_LIVE_CAP's stand-in (a MAYHEM wave keeps the larger of it and FF_MAYHEM_LIVE_CAP); score: the wave's points x. Row 3 is written out for the reader only (firefight_waves.h never reads it). */
typedef struct { float units, interval, damage_add, health; signed char reach_shift; unsigned char live_cap; float score; } ffd_step_t;
#define FFD_STEP_TODAY_LIVE_CAP 12   /* = FF_LIVE_CAP (firefight_waves.h asserts it) */
#define FFD_STEP_TOP_LIVE_CAP 16     /* = FF_MAYHEM_LIVE_CAP: steps 5 and 6 above 12 alive are the frame rate risk the plan names (the lead lowers them with MAYHEM's) */
static const ffd_step_t ffd_steps[FF_STEPS] = {
    { 0.60f, 1.30f, -0.15f, 0.80f, -2,  5, 0.50f },   /* step 0 (a 1 star contract on EASY): 5 alive at once (Lead 2026-11-08, her mission 1 on EASY solo; was 8) */
    { 0.75f, 1.20f, -0.10f, 0.90f, -1, 10, 0.65f },
    { 0.90f, 1.10f, -0.05f, 1.00f,  0, 12, 0.80f },
    { 1.00f, 1.00f,  0.00f, 1.00f,  0, FFD_STEP_TODAY_LIVE_CAP, 1.00f },   /* today */
    { 1.15f, 0.90f,  0.05f, 1.10f,  1, 12, 1.15f },
    { 1.30f, 0.80f,  0.10f, 1.25f,  2, 14, 1.30f },
    { 1.50f, 0.70f,  0.15f, 1.40f,  3, FFD_STEP_TOP_LIVE_CAP, 1.50f },
};
#define FFD_DAMAGE_MIN 0.25f
#define FFD_DAMAGE_MAX 1.0f
/* Step 0 only (a 1 star contract on EASY; Lead 2026-11-08, her mission 1 on EASY solo with nobody to revive): the player never takes more than this share of the enemies' damage
 * (waves 4 to 10 flat), and the rest between two waves is longer. Every other step keeps FFD_DAMAGE_MAX and FF_BREAK_S. */
#define FFD_STEP0_DAMAGE_MAX 0.55f
#define FFD_STEP0_BREAK_S 20.0f
static inline const ffd_step_t *ffd_step(unsigned step) { return &ffd_steps[step < FF_STEPS ? step : FF_STEPS - 1]; }

/* HALOFIRE (firefight_record.h): the FIREFIGHT page's DIFFICULTY row is kept in the flags byte, bits 4-6, as level + 1 (bit 0 FFR_FLAG_FPS30, bits 1-3 PLAYERS: firefight_players.h).
 * 0 (no file, an older file, a bad value) reads NORMAL. */
#define FFD_FLAG_SHIFT 4u
#define FFD_FLAG_MASK 0x70u
static inline unsigned ffd_level_from_flags(unsigned flags) {
    const unsigned v = (flags & FFD_FLAG_MASK) >> FFD_FLAG_SHIFT;
    return v == 0u || v > (unsigned)FF_DIFFS ? (unsigned)FF_DIFF_NORMAL : v - 1u;
}
static inline unsigned ffd_flags_with_level(unsigned flags, unsigned level) {
    if (level >= FF_DIFFS) level = FF_DIFF_LEGENDARY;
    return (flags & ~FFD_FLAG_MASK) | ((level + 1u) << FFD_FLAG_SHIFT);
}

#endif
