/* SH4ZAM-DCE tests: shz_dce_trig.h, the SH-4 side

   trig_kernels.c
   Based on SH4ZAM by Falco Girgis (https://github.com/gyrovorbis/sh4zam).
   Copyright (c) 2025, 2026 Falco Girgis and SH4ZAM Contributors.
   MIT License: see ../../LICENSE.

   Built by sh-elf-gcc (-ml -m4-single; -O2 and -O3; the strict flags and the -ffast-math flags) and run by trig_check.c through the
   interpreter (tests/sh4run). The job runs the reworks and SH4ZAM's routines on the same input into separate outputs; the host
   compares both with the true angles. This file is also the compile check of the header: it calls every public routine.
*/

#include <sh4zam_dce/shz_dce_trig.h>

#include "trig_jobs.h"

#define P(type, addr) ((type)(uintptr_t)(addr))

void t_trig(job_trig_t *j) {
    const float *in = P(const float *, j->in);
    float *as = P(float *, j->asin_dce), *ac = P(float *, j->acos_dce), *os = P(float *, j->asin_shz), *oc = P(float *, j->acos_shz);
    for (uint32_t i = 0; i < j->count; i++) {
        as[i] = shz_dce_asinf(in[i]);
        ac[i] = shz_dce_acosf(in[i]);
    }
    for (uint32_t i = 0; i < j->count; i++) {
        os[i] = shz_asinf(in[i]);
        oc[i] = shz_acosf(in[i]);
    }
}
