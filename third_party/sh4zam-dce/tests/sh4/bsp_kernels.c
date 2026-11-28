/* SH4ZAM-DCE tests: shz_dce_bsp.h, the SH-4 side

   bsp_kernels.c
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.
*/

#include <sh4zam_dce/shz_dce_bsp.h>

#include "bsp_jobs.h"

#define P(type, addr) ((type)(uintptr_t)(addr))

void t_bsp_single(job_bsp_t *j) {
    uint32_t va = 0u, vc = 0u;
    j->ret_asm = shz_dce_bsp_descend_single(P(const uint32_t *, j->nodes), j->node_count,
                                            P(const float *, j->planes), j->plane_count,
                                            j->ni, P(const float *, j->center), j->radius,
                                            (int)j->max_depth, &va);
    j->ret_c = shz_dce_bsp_descend_single_c(P(const uint32_t *, j->nodes), j->node_count,
                                            P(const float *, j->planes), j->plane_count,
                                            j->ni, P(const float *, j->center), j->radius,
                                            (int)j->max_depth, &vc);
    j->vis_asm = va;
    j->vis_c = vc;
}

void t_bsp_segment(job_bsp_t *j) {
    uint32_t va = 0u, vc = 0u;
    j->ret_asm = shz_dce_bsp_descend_segment(P(const uint32_t *, j->nodes), j->node_count,
                                             P(const float *, j->planes), j->plane_count,
                                             j->ni, P(const float *, j->center), P(const float *, j->center2),
                                             (int)j->max_depth, &va);
    j->ret_c = shz_dce_bsp_descend_segment_c(P(const uint32_t *, j->nodes), j->node_count,
                                             P(const float *, j->planes), j->plane_count,
                                             j->ni, P(const float *, j->center), P(const float *, j->center2),
                                             (int)j->max_depth, &vc);
    j->vis_asm = va;
    j->vis_c = vc;
}
