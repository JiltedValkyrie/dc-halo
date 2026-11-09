/* KOS side of crossplay_provider.c: worker thread, link, disc trust anchor and official pins, VMU seed.
 * The seed is only local entropy and clock; no account, key or token leaves it. */
#include "crossplay_provider.h"
#include "crossplay_official.h"
#include "directory_platform.h"
#include "../net.h"
#include <kos.h>
#include <arch/timer.h>
#include <stdio.h>
#ifndef DIRECTORY_CONFIG_ROOT
#define DIRECTORY_CONFIG_ROOT "/cd"
#endif

int crossplay_platform_modem(void) { return net_link_type() == NET_LINK_MODEM; }
int crossplay_platform_link(void) {
    switch (net_link_state()) {
    case NET_L_UP: return CROSSPLAY_LINK_UP;
    case NET_L_FAILED: return CROSSPLAY_LINK_FAILED;
    case NET_L_DOWN: return net_link_open(0, NULL) < 0 ? CROSSPLAY_LINK_FAILED : CROSSPLAY_LINK_OPENING;
    default: return CROSSPLAY_LINK_OPENING;
    }
}
void crossplay_platform_link_close(void) { if (net_link_state() != NET_L_DOWN) net_link_close(); }
uint32_t crossplay_platform_ms(void) { return (uint32_t)timer_ms_gettime64(); }
uint32_t crossplay_platform_us(void) { return (uint32_t)timer_us_gettime64(); }
static void *painted(void *arg) {
    void *(*const *pair)(void *) = arg;
    void *(*fn)(void *) = pair[0];
    void *context = (void *)pair[1];
    free(arg);
    directory_stack_paint();
    void *r = fn(context);
    directory_stack_row();
    return r;
}
int crossplay_platform_start(void *(*fn)(void *), void *context, void **thread) {
    void **pair = malloc(2 * sizeof *pair);
    if (!pair) return -1;
    pair[0] = (void *)fn; pair[1] = context;
    const kthread_attr_t attr = { .create_detached = false, .stack_size = 32 * 1024, .prio = PRIO_DEFAULT, .label = "xplist" };
    *thread = thd_create_ex(&attr, painted, pair);
    if (!*thread) { free(pair); return -1; }
    return 0;
}
void crossplay_platform_join(void *thread) { thd_join(thread, NULL); }
size_t crossplay_platform_ca(uint8_t *out, size_t cap) {
    FILE *f = fopen(DIRECTORY_CONFIG_ROOT "/XPLISTCA.DER", "rb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    size_t n = fread(out, 1, cap, f);
    if (fgetc(f) != EOF) n = 0; /* larger than any one root */
    fclose(f);
    return n;
}
size_t crossplay_platform_pins(char *out, size_t cap) {
    FILE *f = fopen(DIRECTORY_CONFIG_ROOT "/XPPINS.CFG", "rb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    const size_t n = fread(out, 1, cap, f); /* cap is one over the longest valid file: longer is refused */
    fclose(f);
    return n;
}
int crossplay_platform_seed(void *context, uint8_t out[64], uint32_t *utc) {
    (void)context;
    return directory_platform_seed(out, utc);
}
int crossplay_platform_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *stats) { return crossplay_https_get(f, stats); }
void crossplay_platform_report(const crossplay_fetch_stats_t *s, const crossplay_catalog_t *c, int error,
                               uint32_t poll_max_us, uint32_t frame_max_us, uint32_t frames) {
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    /* Once per fetch; numbers only. */
    printf("XPLIST error=%d http=%u tls=%d bytes=%u ms_dns=%u ms_hs=%u ms_total=%u tls_peak=%u lines=%u kept=%u bad=%u dup=%u long=%u poll_max_us=%u frame_max_us=%u frames=%u heap=%u\n",
           error, s->status, s->tls, (unsigned)s->bytes, (unsigned)s->ms_dns, (unsigned)s->ms_handshake, (unsigned)s->ms_total,
           (unsigned)s->tls_peak, c->lines, c->count, c->malformed, c->duplicates, c->oversized,
           (unsigned)poll_max_us, (unsigned)frame_max_us, (unsigned)frames, (unsigned)directory_platform_heap_free());
#else
    (void)s; (void)c; (void)error; (void)poll_max_us; (void)frame_max_us; (void)frames;
#endif
}
