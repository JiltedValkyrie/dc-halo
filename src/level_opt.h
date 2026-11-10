#ifndef DCE_LEVEL_OPT_H
#define DCE_LEVEL_OPT_H
/* LEVEL_MODELS_O3 (Makefile, tracker F-LEVEL-O3; ON by default since her yes 2026-11-10, =0 is the A/B escape; a relink, no bake): level.c's 20 hot draw functions (LEVEL_HOT) at -O3 in the
 * -O2 file (optimize attribute: sh-elf-gcc 15.2 has no ICE on them). =0: every macro here is empty and level.c skips its level_pv.h include, so
 * level.o is the code of before (tests/test_level_opt.py; the loadable ELF bytes, tracker row).
 * 1: the F78 / F82 display paths (the a10 command display and NAV wall screens, AGENTS.md FROZEN) keep their -O2 code out of line (LEVEL_DISPLAY; an -O2
 * function is not inlined into an -O3 caller): si_fill, lm_layer_fill, chunk_argb (the BSP self-illumination colour), the texanim_* transforms, and
 * part_vertices through twelve -O2 wrappers, one per call draw_part makes (level_pv.h), so each keeps the specialised loop it has today. */
#ifndef LEVEL_MODELS_O3
#define LEVEL_MODELS_O3 0
#endif
#ifndef LEVEL_OPT_PROOF   /* tests/test_level_opt.py only: the switch's layout with LEVEL_HOT empty (the display functions as built ON, their callers at -O2) */
#define LEVEL_OPT_PROOF 0
#endif

#if LEVEL_MODELS_O3 && !LEVEL_OPT_PROOF
#define LEVEL_HOT __attribute__((optimize("O3")))
#else
#define LEVEL_HOT
#endif
#if LEVEL_MODELS_O3
#define LEVEL_DISPLAY __attribute__((noinline))
#else
#define LEVEL_DISPLAY
#endif

#endif
