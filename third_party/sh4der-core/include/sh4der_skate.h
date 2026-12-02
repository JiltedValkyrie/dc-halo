/*
   ███████╗██╗  ██╗ █████╗ ████████╗███████╗
   ██╔════╝██║ ██╔╝██╔══██╗╚══██╔══╝██╔════╝
   ███████╗█████╔╝ ███████║   ██║   █████╗
   ╚════██║██╔═██╗ ██╔══██║   ██║   ██╔══╝
   ███████║██║  ██╗██║  ██║   ██║   ███████╗
   ╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝   ╚═╝   ╚══════╝

   SH4DER-PVR: skate (a skateboard run as a function of time)

   sh4der_skate.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used here.

   RECOMMENDED (nothing here is measured on a console; wiki/limits/header-recommended.md)
   Start with: sh4der_skate_init's values: a ring of 3.2 m, 2.6 m/s, a trick cycle of 6.4 s, an ollie of 0.32 m
   Cost:       NOT MEASURED. ESTIMATE, a call: a few multiplies, two sine-cosines and one arc tangent, no state
   Status:     PROTOTYPE: host tested (test/skate_test.c); NOT RUN on a console
   Do:         call it with the time since the run began (any time: it is a pure function, so a run can be replayed or
               jumped to); give the rider's feet to the board through the pose, not the other way round
   Do not:     keep the result between frames as state (call it again); read `flip` as a count of turns (it is 0 .. 2 pi)
   See:        wiki/effects/skate.md (settings, human guide), README.md "The skate effect"
*/

/** \file    sh4der_skate.h
    \brief   The run of a skateboard rider as a pure function of the time: where the board is on a ring, which way it
             points, how fast it goes, and the numbers a pose needs (a push, a crouch, a hop with the nose up, a kickflip,
             a lean into the turn). It draws nothing and keeps nothing.

    A cycle of `cycle_s` seconds repeats. In it (the shares are of the cycle): 0 .. 0.35 three pushes with the rear foot;
    0.35 .. 0.62 rolling; 0.62 .. 0.70 down into a crouch; 0.70 .. 0.80 in the air (an ollie: the board lifts by `hop`
    metres on a parabola, the nose rises and falls back); 0.80 .. 1 rolling out of the landing's crouch. Every second
    cycle the board turns once about its own length in the air (a kickflip). The numbers are continuous across every
    edge, so a pose built on them does not jump.

    The path. The board rolls round a ring of `radius` metres at a speed that breathes by `breathe` over each cycle:
    the distance rolled is closed form, so any time is one call. The ring starts at the origin facing +z and turns toward
    +x (heading 0 faces +z, the forward vector is (sin h, 0, cos h)).

    Units: metres, seconds, radians.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sine-cosine, arc tangent).

    Version and maturity: wiki/status/maturity.md
    The effect: a rider that pushes, rolls, hops and flips the board, with no state.
    Typical use: a skater demo, a wheeled toy.
    Use it for: a character animation that wants to be a function of the clock.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_SKATE_H
#define SH4DER_SKATE_H

#include "sh4der_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \name Cycle shares (of one trick cycle)
    @{ */
#define SH4DER_SKATE_PUSH_END   0.35f   /**< \brief The pushes end. */
#define SH4DER_SKATE_ROLL_END   0.62f   /**< \brief The roll ends and the crouch for the ollie begins. */
#define SH4DER_SKATE_POP        0.70f   /**< \brief The board leaves the ground. */
#define SH4DER_SKATE_LAND       0.80f   /**< \brief The board lands. */
#define SH4DER_SKATE_PUSHES     3u      /**< \brief Pushes in the push share. */
/** @} */

/** \brief The run's settings. Filled by sh4der_skate_init, then changed by the caller. */
typedef struct {
    float radius;    /**< \brief The ring's radius, metres (> 0). */
    float speed;     /**< \brief Mean speed, metres a second (> 0). */
    float cycle_s;   /**< \brief Seconds in a trick cycle (> 0). */
    float hop;       /**< \brief The ollie's height, metres (>= 0). */
    float breathe;   /**< \brief How much the speed swells over a cycle, 0 .. 0.5 (a share of `speed`). */
} sh4der_skate_params_t;

/** \brief The run at one time. */
typedef struct {
    float x, z;       /**< \brief The board's place on the ground, metres. */
    float heading;    /**< \brief The board's yaw, radians: 0 faces +z. */
    float speed;      /**< \brief The speed now, metres a second. */
    float dist;       /**< \brief Distance rolled since the start, metres (a wheel's turn is dist over its radius). */
    float lean;       /**< \brief Roll into the turn, radians (positive leans toward the ring's middle). */
    float crouch;     /**< \brief 0 standing up .. 1 deepest. */
    float push_amt;   /**< \brief 0 .. 1: how much the rear foot is pushing now (it rises and falls at the ends of the share). */
    float push_phase; /**< \brief 0 .. 1 through one push: 0 plant, 0.5 the end of the stroke, 1 back on the board. */
    float hop;        /**< \brief Height the board and rider are lifted, metres (0 outside the air). */
    float pitch;      /**< \brief The board's nose up, radians (0 outside the air). */
    float flip;       /**< \brief The board's turn about its length, radians 0 .. 2 pi (0 when there is no kickflip). */
    unsigned cycle;   /**< \brief Which cycle: 0, 1, 2 ... A kickflip happens on the odd ones. */
    unsigned phase;   /**< \brief 0 push, 1 roll, 2 crouch, 3 air, 4 roll out. */
} sh4der_skate_t;

/** \brief The starting values: a ring of 3.2 m, 2.6 m/s, a 6.4 s cycle, an ollie of 0.32 m, a breathe of 0.25. */
static inline void sh4der_skate_init(sh4der_skate_params_t *p) {
    if (!p) return;
    p->radius = 3.2f; p->speed = 2.6f; p->cycle_s = 6.4f; p->hop = 0.32f; p->breathe = 0.25f;
}

/** \brief 1 when every field is in range (NaN is out of range). */
static inline int sh4der_skate_ok(const sh4der_skate_params_t *p) {
    return p && p->radius > 0.0f && p->radius < 1.0e4f && p->speed > 0.0f && p->speed < 1.0e3f && p->cycle_s > 0.0f && p->cycle_s < 1.0e3f
        && p->hop >= 0.0f && p->hop < 100.0f && p->breathe >= 0.0f && p->breathe <= 0.5f;
}

/* hand: smoothstep 0 .. 1 */
static inline float sh4der_skate_smooth_(float x) {
    x = sh4der_sat_(x);
    return x * x * (3.0f - 2.0f * x);
}

/** \brief The run at `t` seconds (t >= 0). Returns 0 and writes nothing for a bad `p`, a null `out` or a t that is not a
    number or is negative. */
static inline int sh4der_skate_at(const sh4der_skate_params_t *p, float t, sh4der_skate_t *out) {
    const float two_pi = 6.2831853f;
    float u, cyc, w, iw, s, h, sn, cs, a, b, k;
    unsigned idx;

    if (!out || !sh4der_skate_ok(p) || !(t >= 0.0f) || !sh4der_finite_(t)) return 0;
    iw = sh4der_div_(1.0f, p->cycle_s);
    w = two_pi * iw;
    cyc = t * iw;
    idx = (unsigned)cyc;
    u = sh4der_frac_(cyc);
    out->cycle = idx;

    /* the path: distance s = V t + (breathe V / w) sin(w t), so the speed is V (1 + breathe cos(w t)) and never goes back */
    sh4der_sincos_(w * t, &sn, &cs);
    s = p->speed * t + p->breathe * p->speed * sh4der_div_(1.0f, w) * sn;
    out->dist = s;
    out->speed = p->speed * (1.0f + p->breathe * cs);
    h = s * sh4der_div_(1.0f, p->radius);
    sh4der_sincos_(h, &a, &b);
    out->heading = h;
    out->x = p->radius * (1.0f - b);
    out->z = p->radius * a;
    out->lean = shz_atan2f(out->speed * out->speed, 9.81f * p->radius);

    /* the trick cycle */
    out->crouch = 0.0f; out->push_amt = 0.0f; out->push_phase = 0.0f; out->hop = 0.0f; out->pitch = 0.0f; out->flip = 0.0f;
    if (u < SH4DER_SKATE_PUSH_END) {
        const float edge = sh4der_div_(1.0f, SH4DER_SKATE_PUSH_END * 0.08f);

        out->phase = 0u;
        out->push_phase = sh4der_frac_(u * sh4der_div_((float)SH4DER_SKATE_PUSHES, SH4DER_SKATE_PUSH_END));
        out->push_amt = sh4der_skate_smooth_(u * edge) * sh4der_skate_smooth_((SH4DER_SKATE_PUSH_END - u) * edge);
        out->crouch = 0.25f * out->push_amt;
    } else if (u < SH4DER_SKATE_ROLL_END) {
        out->phase = 1u;
    } else if (u < SH4DER_SKATE_POP) {
        out->phase = 2u;
        out->crouch = sh4der_skate_smooth_((u - SH4DER_SKATE_ROLL_END) * sh4der_div_(1.0f, SH4DER_SKATE_POP - SH4DER_SKATE_ROLL_END));
    } else if (u < SH4DER_SKATE_LAND) {
        k = (u - SH4DER_SKATE_POP) * sh4der_div_(1.0f, SH4DER_SKATE_LAND - SH4DER_SKATE_POP);   /* 0 .. 1 in the air */
        out->phase = 3u;
        out->hop = p->hop * 4.0f * k * (1.0f - k);
        out->crouch = 1.0f - 0.8f * sh4der_skate_smooth_(k * 3.0f);        /* the legs straighten on the way up, and meet the landing at 0.2 */
        sh4der_sincos_(3.14159265f * k, &sn, &cs);
        out->pitch = 0.5f * sn * (1.0f - k);                                /* the nose lifts early and is back by the landing */
        if (idx & 1u) out->flip = two_pi * sh4der_skate_smooth_((k - 0.1f) * sh4der_div_(1.0f, 0.8f));
    } else {
        out->phase = 4u;
        out->crouch = 0.2f * (1.0f - sh4der_skate_smooth_((u - SH4DER_SKATE_LAND) * sh4der_div_(1.0f, 0.1f)));
    }
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_SKATE_H */
