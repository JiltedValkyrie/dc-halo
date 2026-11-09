#ifndef DCE_LEVEL_PV_H
#define DCE_LEVEL_PV_H
/* level.c includes this right before draw_part, and only when LEVEL_MODELS_O3 is 1 (level_opt.h, tracker F-LEVEL-O3); level.c #undefs part_vertices after
 * draw_part. OFF never reads it: draw_part's calls keep their text and level.o is the code of before (tests/test_level_opt.py, the tracker row's ELF compare). */

/* part_vertices (always_inline) inlined into one -O2 wrapper per call of draw_part (LEVEL_HOT): the call's literal arguments (the modes, jig and the
 * zero colours / shade terms) are written into the wrapper, so its loop is the one the inlined call specialises today; the unused parameters are ignored. */
#define PV_WRAP(sk, mo, jig, FR, FG, FB, SB, SM) \
    LEVEL_DISPLAY static void pv_##sk##_##mo##_##jig(const model_t *m, const uint8_t *src, uint32_t n, float fr, float fg, float fb, float sh_base, float sh_mul) { \
        (void)fr; (void)fg; (void)fb; (void)sh_base; (void)sh_mul; \
        part_vertices(m, src, n, sk, mo, FR, FG, FB, SB, SM, jig); \
    }
PV_WRAP(1, PV_FLAT, 1, fr, fg, fb, 0, 0) PV_WRAP(1, PV_FLAT, 0, fr, fg, fb, 0, 0) PV_WRAP(1, PV_SHADE, 0, 0, 0, 0, sh_base, sh_mul)
PV_WRAP(1, PV_FLASH, 0, 0, 0, 0, sh_base, sh_mul) PV_WRAP(1, PV_LIT, 0, 0, 0, 0, 0, 0) PV_WRAP(1, PV_LIT_FLASH, 0, 0, 0, 0, 0, 0)
PV_WRAP(0, PV_FLAT, 1, fr, fg, fb, 0, 0) PV_WRAP(0, PV_FLAT, 0, fr, fg, fb, 0, 0) PV_WRAP(0, PV_SHADE, 0, 0, 0, 0, sh_base, sh_mul)
PV_WRAP(0, PV_FLASH, 0, 0, 0, 0, sh_base, sh_mul) PV_WRAP(0, PV_LIT, 0, 0, 0, 0, 0, 0) PV_WRAP(0, PV_LIT_FLASH, 0, 0, 0, 0, 0, 0)

/* draw_part's twelve part_vertices calls go to the wrappers ('##' keeps PV_FLAT etc. as written) */
#define part_vertices(m_, src_, n_, sk, mo, fr, fg, fb, sh_base, sh_mul, jig) pv_##sk##_##mo##_##jig(m_, src_, n_, fr, fg, fb, sh_base, sh_mul)

#endif
