#ifndef DCE_POSTGAME_CAP_H
#define DCE_POSTGAME_CAP_H
#include <stdint.h>
/* PR #222-#226 perf re-review P3: a native match's final-score drain (opence_lobby.c event(): lobby finished == 1) had no time limit: the UDP window is 450 ticks, TCP is never capped,
 * so a host that keeps sending kept the drain (and its 0.1-0.5 ms a frame, ESTIMATE) alive for as long as the report stood. The report is on screen from the end plus 7 s; 30 s of
 * wall time after the end was first seen is far past every final score. Then level.c seals the report (finished = 2) as a settings or pregame frame would. Wrap-safe; a zero start
 * (the end not seen yet) never expires. */
#define MP_POSTGAME_DRAIN_MS 30000u
static inline int mp_postgame_drain_over(uint32_t start_ms, uint32_t now_ms) {
    if (!start_ms) return 0;
    const uint32_t elapsed = now_ms - start_ms;
    return elapsed < UINT32_C(0x80000000) && elapsed >= MP_POSTGAME_DRAIN_MS;
}
#endif
