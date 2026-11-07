/* Opt-in title-loop wall-time diagnostic. No clock, state or arguments when OFF. */
#ifndef MENU_TIMING_PROBE_H
#define MENU_TIMING_PROBE_H
#ifndef MENU_TIMING_PROBE
#define MENU_TIMING_PROBE 0
#endif

#if MENU_TIMING_PROBE
#include <stdint.h>
enum { MTP_CONTROLS, MTP_LOGIC, MTP_AUDIO, MTP_UI, MTP_SCENE,
       MTP_WAIT, MTP_UPLOAD, MTP_PREPARE, MTP_SUBMIT, MTP_BUCKETS };
enum { MTP_WINDOW = 30, MTP_LINE_LIMIT = 10 };
typedef struct {
    uint64_t us[MTP_BUCKETS], outer_at, scene_at;
    unsigned page;
    uint16_t frames;
    uint8_t lines, active;
} menu_timing_probe_t;
_Static_assert(sizeof(menu_timing_probe_t) <= 104, "menu timing diagnostic RAM budget");
extern menu_timing_probe_t menu_timing_probe;

static inline void mtp_discard(menu_timing_probe_t *p) {
    p->frames = 0;
    p->active = 0;
}
static inline void mtp_begin(menu_timing_probe_t *p, unsigned page, uint64_t now) {
    if (p->lines >= MTP_LINE_LIMIT) return;
    if (p->page != page) p->frames = 0;
    if (!p->frames) for (unsigned i = 0; i < MTP_BUCKETS; ++i) p->us[i] = 0;
    p->page = page;
    p->outer_at = now;
    p->active = 1;
}
static inline void mtp_outer(menu_timing_probe_t *p, unsigned bucket, uint64_t now) {
    p->us[bucket] += now - p->outer_at;
    p->outer_at = now;
}
static inline void mtp_scene(menu_timing_probe_t *p, unsigned bucket, uint64_t now) {
    p->us[bucket] += now - p->scene_at;
    p->scene_at = now;
}
/* Called after scene total closes. Printing stays outside measured interval. */
static inline int mtp_finish(menu_timing_probe_t *p, unsigned page, int leaving) {
    if (!p->active) return 0;
    p->active = 0;
    if (page != p->page || leaving) { p->frames = 0; return 0; }
    if (++p->frames != MTP_WINDOW) return 0;
    p->frames = 0;
    ++p->lines;
    return 1;
}

#define MTP_BEGIN(page) do { if (menu_timing_probe.lines < MTP_LINE_LIMIT) \
    mtp_begin(&menu_timing_probe, (page), timer_us_gettime64()); } while (0)
#define MTP_OUTER(bucket) do { if (menu_timing_probe.active) \
    mtp_outer(&menu_timing_probe, (bucket), timer_us_gettime64()); } while (0)
#define MTP_SCENE_BEGIN() do { if (menu_timing_probe.active) \
    menu_timing_probe.scene_at = timer_us_gettime64(); } while (0)
#define MTP_SCENE_END(bucket) do { if (menu_timing_probe.active) \
    mtp_scene(&menu_timing_probe, (bucket), timer_us_gettime64()); } while (0)
#define MTP_DISCARD() mtp_discard(&menu_timing_probe)
#else
#define MTP_BEGIN(page) ((void)0)
#define MTP_OUTER(bucket) ((void)0)
#define MTP_SCENE_BEGIN() ((void)0)
#define MTP_SCENE_END(bucket) ((void)0)
#define MTP_DISCARD() ((void)0)
#endif
#endif
