/* The visible length of a projectile's contrail streak in the campaign (FEATURE_GAPS F6 TRAILS, A and B). Portable, host tested by tests/contrail_tail_test.c (tests/test_contrail_tail.py).
 * OpenCE (CONFIRMED in the tracker's tag read): items/projectiles.c :575-580 attaches the projectile's `contrail` (effects/contrails.c :367 contrails_update, :587 contrail_update_points:
 * a point is dropped at a rate and lives its point lifetime, the ribbon runs from the head back along the path): plasma rifle bolt 30 points/s for about 1.2 s, width 0.10 to 0.035;
 * Scorpion shell (vehicles\scorpion\shell) 250 points/s for about 1.0 s, width 0.05 to 0.15. The ribbon is therefore the projectile's speed x the point life long (tens of wu).
 * The port drew 0.9 wu for every projectile (ff_bullets.h ffb_campaign_tail). Halo: DCE ADAPTATION (HYPOTHESIS, check on a boot): a streak is one quad (4 vertices, 0 VRAM) that fades by
 * its own alpha, not a ribbon of points that thins, so only the bright part of the ribbon is drawn: speed x CT_*_TICKS, no longer than CT_*_MAX_WU. The numbers are the knobs. */
#ifndef DCE_CONTRAIL_TAIL_H
#define DCE_CONTRAIL_TAIL_H

#define CT_FLOOR_WU 0.9f        /* never shorter than the old streak */
#define CT_BOLT_TICKS 10.0f     /* UNUSED since 2026-10-30: her ruling, a plasma bolt has no tail (level.c head_only); kept so the host test still pins the arithmetic */
#define CT_BOLT_MAX_WU 8.0f
#define CT_SHELL_TICKS 15.0f    /* half of the Scorpion shell's 30 tick ribbon */
#define CT_SHELL_MAX_WU 30.0f

/* speed in wu / tick; the tail in wu */
static inline float contrail_tail_wu(float speed, float ticks, float max_wu) {
    float t = speed * ticks;
    if (t > max_wu) t = max_wu;
    return t < CT_FLOOR_WU ? CT_FLOOR_WU : t;
}

#endif
