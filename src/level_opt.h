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
/* LEVEL_COLD (a50_control heap gate, 2026-11-10, tracker F-B10-LEVEL-COLD): functions that never run in a gameplay frame (the ONI DATABASE viewer, the
 * DEBUG INFO / serial diag rows, the level and model loaders) are marked cold, so GCC builds them for size (level.o text -67 KB) and lays their call
 * paths out of the hot code. Never on a function called every frame, a LEVEL_HOT or a LEVEL_DISPLAY one (tests/test_level_opt.py). Not optimize("Os"):
 * sh-elf-gcc 15.2 refuses the SH4ZAM always_inline helpers under it (target option mismatch), and optimize("O1") hits an ICE. Never on level_gallery itself: cold there is an ICE (gen_reg_rtx in reload) with the image's -m4-single ABI. The Makefile passes -DLEVEL_COLD_SIZE=1 (make LEVEL_COLD_SIZE=0: A/B); unset it is empty, as LEVEL_HOT is. */
#ifndef LEVEL_COLD_SIZE
#define LEVEL_COLD_SIZE 0
#endif
#if LEVEL_COLD_SIZE
#define LEVEL_COLD __attribute__((cold))
/* sh-elf-gcc 15.2 ICE (gen_reg_rtx in reload, thruster_cast) in the cold build once level.c grew past #300's few bytes (gate run b57bfa7a, bisected to 29bc029d): the function the ICE names is marked hot there; the default build is untouched. */
#define LEVEL_COLD_ICE_GUARD __attribute__((hot))
#else
#define LEVEL_COLD
#define LEVEL_COLD_ICE_GUARD
#endif
#if LEVEL_MODELS_O3
#define LEVEL_DISPLAY __attribute__((noinline))
#else
#define LEVEL_DISPLAY
#endif

#endif
