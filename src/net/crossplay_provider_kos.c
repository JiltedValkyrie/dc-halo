/* KOS side of crossplay_provider.c: worker thread, link, official pins, VMU seed.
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
#include "../dce_mem.h"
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
void crossplay_platform_link_close(void) { if (net_link_state() != NET_L_DOWN) net_link_close_unless_held(); }   /* F-NET-CONNECT-FIRST */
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
size_t crossplay_platform_pins(char *out, size_t cap) {
    FILE *f = fopen(DIRECTORY_CONFIG_ROOT "/XPPINS.CFG", "rb");
    if (!f) return 0;
    setvbuf(f, NULL, _IONBF, 0);
    const size_t n = fread(out, 1, cap, f); /* cap is one over the longest valid file: longer is refused */
    fclose(f);
    return n;
}
/* #423 (FIND MATCH without DIRDCE.CFG): a console with no VMU seed (no DCE setup) still loads the public list. The list is public data and its integrity is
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
    dce_memcpy(ikm, &ns, 8); dce_memcpy(ikm + 8, &us, 4); dce_memcpy(ikm + 12, &rt, 4); dce_memcpy(ikm + 16, &fr, 4); dce_memcpy(ikm + 20, &ar, 4); dce_memcpy(ikm + 24, &n, 4);
    const uint32_t sp = (uint32_t)(uintptr_t)&mi, used = (uint32_t)mi.uordblks;
    dce_memcpy(ikm + 28, &sp, 4); dce_memcpy(ikm + 32, &used, 4);   /* the caller's stack address and the used heap */
    dce_memcpy(ikm + 36, edge_ns, sizeof edge_ns); dce_memcpy(ikm + 36 + sizeof edge_ns, &last_dns_ms, 4); dce_memcpy(ikm + 40 + sizeof edge_ns, &last_hs_ms, 4);
    /* HKDF-SHA256 by hand from xp_hmac (extract with the label as salt, expand two blocks, empty info) */
    uint8_t prk[32], blk[33];
    xp_hmac((const uint8_t *)"HaloDCE list seed", 17, ikm, sizeof ikm, prk);
    blk[0] = 1; xp_hmac(prk, sizeof prk, blk, 1, out);
    dce_memcpy(blk, out, 32); blk[32] = 2; xp_hmac(prk, sizeof prk, blk, 33, out + 32);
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
    {   /* XPHEAP: the free heap at this same point (the job still held) after the page's 1st own refetch and after every 20th, five rows at most: a fetch that leaks shows as a falling number */
        static uint32_t background_jobs, free_first, rows_out;
        if (c->background) {
            const uint32_t free_now = (uint32_t)directory_platform_heap_free();
            if (++background_jobs == 1u) free_first = free_now;
            else if (background_jobs % 20u == 0u && rows_out < 5u) {
                rows_out++;
                printf("XPHEAP background_fetches=%u free_first=%u free_now=%u change=%d\n", (unsigned)background_jobs, (unsigned)free_first, (unsigned)free_now, (int)(free_now - free_first));
            }
        }
    }
    /* Numbers only. The page fetches by itself every few seconds, so the two rows are printed when the answer CHANGED (error, status, lines, kept, any count) and else
     * every 24th fetch: at 115,200 baud two rows are about 40 ms of serial time. XPREASON: how many listed games fell under each crossplay_reason (crossplay_catalog.h),
     * so a grey list names its cause: candidate may join; route = no invite route; the rest are refusals. pinned = kept rows carrying a disc pin's key hash. */
    static uint32_t last_sig, quiet;
    uint32_t sig = (uint32_t)error * 31u + s->status + (uint32_t)c->lines * 131u + (uint32_t)c->count * 137u + (uint32_t)c->malformed * 139u + (uint32_t)c->pinned * 149u + s->dns_fallback * 151u;
    for (unsigned i = 0; i < CP_REASON_COUNT; i++) sig = sig * 33u + c->reasons[i];
    for (unsigned i = 0; i < CP_VERSION_HIST; i++) sig = sig * 33u + c->version_value[i] * 7u + c->version_count[i];
    if (sig == last_sig && ++quiet < 24u) return;
    last_sig = sig; quiet = 0;
    printf("XPLIST error=%d http=%u sock=%d bytes=%u ms_dns=%u dns_fallback=%u errno=%u ms_total=%u lines=%u kept=%u bad=%u dup=%u long=%u poll_max_us=%u frame_max_us=%u frames=%u heap=%u\n",
           error, s->status, s->tls, (unsigned)s->bytes, (unsigned)s->ms_dns, (unsigned)s->dns_fallback, (unsigned)s->err_no, (unsigned)s->ms_total,
           c->lines, c->count, c->malformed, c->duplicates, c->oversized,
           (unsigned)poll_max_us, (unsigned)frame_max_us, (unsigned)frames, (unsigned)directory_platform_heap_free());
    printf("XPREASON candidate=%u route=%u modem=%u full=%u modem_players=%u modem_mode=%u modem_vehicles=%u map=%u mode=%u capacity=%u dedicated=%u version=%u stale=%u closed=%u pinned=%u pins=%u over64=%u\n",
           c->reasons[CP_REASON_CANDIDATE], c->reasons[CP_REASON_ROUTE], c->reasons[CP_REASON_MODEM], c->reasons[CP_REASON_FULL], c->reasons[CP_REASON_MODEM_PLAYERS],
           c->reasons[CP_REASON_MODEM_MODE], c->reasons[CP_REASON_MODEM_VEHICLES], c->reasons[CP_REASON_MAP], c->reasons[CP_REASON_MODE], c->reasons[CP_REASON_CAPACITY],
           c->reasons[CP_REASON_DEDICATED], c->reasons[CP_REASON_VERSION], c->reasons[CP_REASON_STALE], c->reasons[CP_REASON_CLOSED], c->pinned,
           crossplay_official_count(), c->unscanned);
    {   /* XPKINDS: what the answer held, counts only (no name, no address): the network versions by value (field 8), then the hosting (field 12) and protocol (field 13) words.
         * XPCAND: up to 8 listed games a console may try (CP_REASON_CANDIDATE), as map/version/hosting/protocol/pinned, in the page's order. */
        printf("XPKINDS ver=");
        for (unsigned i = 0; i < CP_VERSION_HIST && c->version_count[i]; i++) printf("%s%u:%u", i ? "," : "", (unsigned)c->version_value[i], (unsigned)c->version_count[i]);
        if (c->version_other) printf(",other:%u", (unsigned)c->version_other);
        printf(" host=");
        for (unsigned i = 0; i < CP_HOST_COUNT; i++) printf("%s%s:%u", i ? "," : "", crossplay_host_name(i), (unsigned)c->hosting[i]);
        printf(" proto=");
        for (unsigned i = 0; i < CP_PROTO_COUNT; i++) printf("%s%s:%u", i ? "," : "", crossplay_proto_name(i), (unsigned)c->protocol[i]);
        printf("\n");
        unsigned listed = 0, shown = 0;
        const crossplay_row_t *rows = crossplay_provider_list(&listed);
        printf("XPCAND n=%u", (unsigned)c->reasons[CP_REASON_CANDIDATE]);
        for (unsigned i = 0; rows && i < listed && shown < 8u; i++) {
            if (rows[i].reason != CP_REASON_CANDIDATE) continue;
            printf(" %s/v%u/%s/%s/%s", rows[i].map, (unsigned)rows[i].version, crossplay_host_name(rows[i].hosting),
                   crossplay_proto_name(rows[i].protocol), rows[i].official ? "pinned" : "-");
            shown++;
        }
        printf("\n");
    }
#else
    (void)s; (void)c; (void)error; (void)poll_max_us; (void)frame_max_us; (void)frames;
#endif
}
