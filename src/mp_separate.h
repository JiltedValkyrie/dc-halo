/* MULTIPLAYER bot separation (GitHub issue #18: match bots stand inside each other and inside the human). MP ELF only (level.c mp_level_separate). Pure, host tested by
 * tests/mp_separate_test.c.
 * - OpenCE collides a living biped with the other bipeds as a pill (bipeds.c:2578-2584, collision_move_pill :2633); the port's actor move sweeps the world only (the same gap
 *   firefight_separate fills for the wave). This is that function's pair rule for a match: every pair of live bodies closer in xy than their two radii, at about one height
 *   (|dz| <= MP_SEP_DZ_WU), is pushed apart, the push of a body summed over its pairs, at most MP_SEP_STEP a frame.
 * - Halo: DCE DEPARTURE: OpenCE blocks BOTH sides; here only a bot yields. The human body (fixed) is never moved by this, so a bot pair splits half and half, a bot against the
 *   human gives the whole overlap. Leftover difference: the human can still walk into a bot (his own move is not blocked), and stand inside it until the bot has stepped out.
 * - The spacing is the two collision radii (the human's pill radius too), not MP_BOT_MELEE_WU: a melee bot stands at 1.5 wu, the push only undoes an overlap. */
#ifndef DCE_MP_SEPARATE_H
#define DCE_MP_SEPARATE_H

#include <stdint.h>
#include "sh4zam/shz_sh4zam.h"

#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define MP_SEP_MAX 32            /* MP_MAX_PLAYERS: the human and the bots */
#else
#define MP_SEP_MAX 16            /* MP_MAX_PLAYERS: the human and the bots */
#endif
#define MP_SEP_STEP 0.05f        /* wu a frame at most (FF_SEP_STEP) */
#define MP_SEP_DZ_WU 1.0f        /* bodies further apart in height than this are on different floors */

typedef struct {
    float pos[3];
    float radius;
    uint8_t live;                /* alive, on foot, not seated */
    uint8_t fixed;               /* never pushed (the human) */
} mp_sep_body_t;

/* push[i] = the xy step body i takes this frame (0 for a dead, seated or fixed body). n <= MP_SEP_MAX. */
static inline void mp_separate_push(const mp_sep_body_t *b, unsigned n, float push[][2]) {
    for (unsigned i = 0; i < n; i++) push[i][0] = push[i][1] = 0.0f;
    for (unsigned i = 0; i < n; i++) {
        if (!b[i].live) continue;
        for (unsigned j = i + 1; j < n; j++) {
            if (!b[j].live || (b[i].fixed && b[j].fixed)) continue;
            const float dz = b[i].pos[2] - b[j].pos[2];
            if (dz > MP_SEP_DZ_WU || dz < -MP_SEP_DZ_WU) continue;
            const shz_vec2_t d = shz_vec2_init(b[i].pos[0] - b[j].pos[0], b[i].pos[1] - b[j].pos[1]);
            const float reach = b[i].radius + b[j].radius, d2 = shz_vec2_magnitude_sqr(d);
            if (d2 >= reach * reach) continue;
            shz_vec2_t dir;
            if (d2 > 1.0e-6f) dir = shz_vec2_scale(d, shz_inv_sqrtf(d2));
            else { const shz_sincos_t sc = shz_sincosf((float)(i * 7 + j) * 0.9f); dir = shz_vec2_init(sc.cos, sc.sin); }   /* one spot: a repeatable direction */
            const float over = reach - (d2 > 1.0e-6f ? shz_sqrtf(d2) : 0.0f);
            float pi_ = 0.0f, pj = 0.0f;                      /* the share each side takes: half and half, the whole when the other is fixed */
            if (b[i].fixed) pj = over;
            else if (b[j].fixed) pi_ = over;
            else pi_ = pj = over * 0.5f;
            if (pi_ > MP_SEP_STEP) pi_ = MP_SEP_STEP;
            if (pj > MP_SEP_STEP) pj = MP_SEP_STEP;
            push[i][0] += dir.x * pi_; push[i][1] += dir.y * pi_;
            push[j][0] -= dir.x * pj; push[j][1] -= dir.y * pj;
        }
    }
    for (unsigned i = 0; i < n; i++) {                       /* at most MP_SEP_STEP a frame, as one pair gave */
        const float l2 = push[i][0] * push[i][0] + push[i][1] * push[i][1];
        if (l2 > MP_SEP_STEP * MP_SEP_STEP) { const float k = MP_SEP_STEP * shz_inv_sqrtf(l2); push[i][0] *= k; push[i][1] *= k; }
    }
}

#endif
