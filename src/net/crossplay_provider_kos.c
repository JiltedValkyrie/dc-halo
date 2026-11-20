/* KOS side of crossplay_provider.c: worker thread, link, disc trust anchor and official pins, VMU seed.
 * The seed is only local entropy and clock; no account, key or token leaves it. */
#include "crossplay_provider.h"
#include "crossplay_warthog.h"
#include "crossplay_official.h"
#include "directory_platform.h"
#include "directory_browser.h"
#include "xp_tunnel.h"   /* xp_hmac: HMAC-SHA256, self-contained (the generic crossplay_%.o rule has no mbedtls include path) */
#include <malloc.h>
#include <string.h>
#include <time.h>
#include "../net.h"
#include <kos.h>
#include <arch/timer.h>
#include <stdio.h>
#ifndef DIRECTORY_CONFIG_ROOT
#define DIRECTORY_CONFIG_ROOT "/cd"
#endif

int crossplay_platform_modem(void) { return net_link_type() == NET_LINK_MODEM; }
static void entropy_edges(void);
int crossplay_platform_link(void) {
    entropy_edges();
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
/* #423 (her order: FIND MATCH without DIRDCE.CFG): a console with no VMU seed (no DCE setup) still loads the public list. The list is public data and its integrity is
 * the CA chain + hostname + the pins, not this randomness: a weak client random lets a passive observer read the list, nothing more. So the list ONLY (never a stored, signed or
 * sent-as-identity key; directory_platform_seed stays strict for the publish, relay, console setup and the join route) mixes the clocks and the RAM state through HKDF-SHA256.
 * The time is the RTC (mbedtls checks the certificate dates against it); below the floor (a dead battery reads 1950 / 1998) it is refused as the clock page: no verify-none and
 * no time from the server. */
#define CROSSPLAY_CLOCK_FLOOR 1767225600u   /* 2026-01-01 00:00 UTC: this image is newer than this */
/* Jitter the local seed folds in (Parity ruling 2026-11-17: tens of bits of boot timing alone can be searched): the timer_ns of the last 16 controller button edges seen while the
 * list is polled (the player's own presses, microsecond-scale unpredictable) and the low bits of the last fetch's name lookup / handshake times. ESTIMATE: unmeasured on hardware. */
#define EDGE_RING 16u
static uint64_t edge_ns[EDGE_RING];
static uint32_t edge_n, last_buttons, last_dns_ms, last_hs_ms;
static void edge_add(void) { edge_ns[edge_n++ % EDGE_RING] = timer_ns_gettime64(); }
static void entropy_edges(void) {
    maple_device_t *pad = maple_enum_type(0, MAPLE_FUNC_CONTROLLER);
    cont_state_t *st = pad ? (cont_state_t *)maple_dev_status(pad) : NULL;
    if (!st) return;
    if (st->buttons != last_buttons) { last_buttons = st->buttons; edge_add(); }
}
void crossplay_platform_entropy_note(void) { entropy_edges(); edge_add(); }
static int local_list_seed(uint8_t out[64], uint32_t *utc) {
    static uint32_t counter;
    const time_t now = time(NULL);
    if (now < (time_t)CROSSPLAY_CLOCK_FLOOR || (uint64_t)now > UINT32_MAX) return DB_ERR_CLOCK;
    struct mallinfo mi = mallinfo();
    uint8_t ikm[36 + EDGE_RING * 8 + 8];
    const uint64_t ns = timer_ns_gettime64();
    const uint32_t us = (uint32_t)timer_us_gettime64(), rt = (uint32_t)now, fr = (uint32_t)mi.fordblks, ar = (uint32_t)mi.arena, n = ++counter;
    memcpy(ikm, &ns, 8); memcpy(ikm + 8, &us, 4); memcpy(ikm + 12, &rt, 4); memcpy(ikm + 16, &fr, 4); memcpy(ikm + 20, &ar, 4); memcpy(ikm + 24, &n, 4);
    const uint32_t sp = (uint32_t)(uintptr_t)&mi, used = (uint32_t)mi.uordblks;
    memcpy(ikm + 28, &sp, 4); memcpy(ikm + 32, &used, 4);   /* the caller's stack address and the used heap */
    memcpy(ikm + 36, edge_ns, sizeof edge_ns); memcpy(ikm + 36 + sizeof edge_ns, &last_dns_ms, 4); memcpy(ikm + 40 + sizeof edge_ns, &last_hs_ms, 4);
    /* HKDF-SHA256 by hand from xp_hmac (extract with the label as salt, expand two blocks, empty info) */
    uint8_t prk[32], blk[33];
    xp_hmac((const uint8_t *)"HaloDCE list seed", 17, ikm, sizeof ikm, prk);
    blk[0] = 1; xp_hmac(prk, sizeof prk, blk, 1, out);
    memcpy(blk, out, 32); blk[32] = 2; xp_hmac(prk, sizeof prk, blk, 33, out + 32);
    for (volatile uint8_t *w = ikm; w < ikm + sizeof ikm; w++) *w = 0;
    for (volatile uint8_t *w = prk; w < prk + sizeof prk; w++) *w = 0;
    for (volatile uint8_t *w = blk; w < blk + sizeof blk; w++) *w = 0;
    *utc = (uint32_t)now;
    return DB_ERR_NONE;
}
int crossplay_platform_seed(void *context, uint8_t out[64], uint32_t *utc) {
    (void)context;
    const int error = directory_platform_seed(out, utc);   /* the VMU ratchet when there is one: unchanged */
    return error == DB_ERR_ENTROPY ? local_list_seed(out, utc) : error;
}
int crossplay_platform_get(const crossplay_fetch_t *f, crossplay_fetch_stats_t *stats) { return crossplay_http_get(f, stats); }   /* plain HTTP (crossplay_plain.c): the list needs no TLS */
void crossplay_platform_report(const crossplay_fetch_stats_t *s, const crossplay_catalog_t *c, int error,
                               uint32_t poll_max_us, uint32_t frame_max_us, uint32_t frames) {
    last_dns_ms = (uint32_t)s->ms_dns; last_hs_ms = (uint32_t)s->ms_handshake;   /* #423: seed jitter */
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
