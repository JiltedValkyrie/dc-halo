/*
    ██████╗ ██████╗ ██╗      ██████╗ ██╗   ██╗██████╗
   ██╔════╝██╔═══██╗██║     ██╔═══██╗██║   ██║██╔══██╗
   ██║     ██║   ██║██║     ██║   ██║██║   ██║██████╔╝
   ██║     ██║   ██║██║     ██║   ██║██║   ██║██╔══██╗
   ╚██████╗╚██████╔╝███████╗╚██████╔╝╚██████╔╝██║  ██║
    ╚═════╝ ╚═════╝ ╚══════╝ ╚═════╝  ╚═════╝ ╚═╝  ╚═╝

   SH4DER-PVR: vertex colours from a small palette and two light bytes (thin forward to SH4ZAM-DCE shz_dce_colour.h)

   include/sh4der_colour.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   Measurements and recommended settings: wiki/effects/colour.md
   Start with: sh4der_colour_ground for a run of ground vertices (two 256-entry tables, an add a vertex, the occlusion
               byte and the shadow byte each), out on 32 bytes so each whole line is taken with MOVCA and not read from RAM.
               The model palette (sh4der_colour_pal_t; sh4der_colour_pal_build,
               sh4der_colour_models) is here too, for a client with many palette entries; the shadow demo does not use it.
   Cost:       measured on the wiki page; not measured in the town.
   Status:     ADVISED; to prove: the shadow demo's short run with PSM_COLOUR_GROUND on and off, on a console. The town keeps its two tables with PSM_PAD_LUT.
   Do:         rebuild the palette when amb, sunc or the palette changes; keep the output 32-byte aligned
   Do not:     expect the model palette to give the same bytes as two separately rounded tables: within 2 of 255 a channel
               of the float sum (test/colour_test.c counts it); sh4der_colour_ground is bit for bit the table add
   Maturity:   PROTOTYPE v0.1 (backed by third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_colour.h, host
               tested there: third_party/sh4zam-dce/tests/host/colour_test.c); NOT RUN on a console
   Needs:      SH4ZAM-DCE (<sh4zam_dce/shz_dce_colour.h>) and SH4ZAM.

   colour = albedo x (ambient x a + sun x d), a and d bytes 0 .. 255: the palette entry holds round(255 x albedo x ambient)
   and round(255 x albedo x sun) a channel, and the colour is (pa x a + ps x d + 128) / 256, held at 255.

   Version and maturity: wiki/status/maturity.md
   The effect: nothing on screen (vertex colours within 2 of 255 a channel of the float form). Fewer cache misses.
   Developed for: the shadow demo's ground colours with baked occlusion (demo/psm/psm_scene.h, PSM_COLOUR_GROUND).
   Use it for: thousands of lit vertices a frame from a small palette.

   \author Jilted Valkyrie
*/

#ifndef SH4DER_COLOUR_H
#define SH4DER_COLOUR_H


#include <sh4zam_dce/shz_dce_colour.h>

typedef shz_dce_colour_pal_t sh4der_colour_pal_t;

#define sh4der_colour_rgb_add      shz_dce_colour_rgb_add
#define sh4der_colour_pal_build    shz_dce_colour_pal_build
#define sh4der_colour_eval_one     shz_dce_colour_eval_one
#define sh4der_colour_ground       shz_dce_colour_ground
#define sh4der_colour_ground_c     shz_dce_colour_ground_c
#define sh4der_colour_models       shz_dce_colour_models
#define sh4der_colour_models_c     shz_dce_colour_models_c


#endif /* SH4DER_COLOUR_H */
