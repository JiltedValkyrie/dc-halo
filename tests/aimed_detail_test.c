/* AIMED DETAIL (F-AIMED-FIDELITY): the pure rule of src/aimed_detail.h. */
#include <stdio.h>
#include <string.h>
#include "aimed_detail.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

static void target_rule(void) {
    aimd_target_t t;
    aimd_target_reset(&t);
    CHECK(t.actor == -1);
    CHECK(aimd_target_update(&t, -1, 100) == -1);                 /* nobody aimed at: nobody holds it */
    CHECK(aimd_target_update(&t, 7, 100) == 7);                   /* a new aimed actor takes it at once */
    CHECK(aimd_target_update(&t, -1, 100 + AIMD_HOLD_TICKS - 1) == 7);   /* the aim left: held for the hold */
    CHECK(aimd_target_update(&t, -1, 100 + AIMD_HOLD_TICKS) == -1);      /* the hold ran out */
    CHECK(aimd_target_update(&t, 3, 200) == 3);
    CHECK(aimd_target_update(&t, 5, 205) == 5);                   /* a flick to a second enemy: it takes over at once */
    CHECK(aimd_target_update(&t, -1, 205 + AIMD_HOLD_TICKS - 1) == 5);
    CHECK(aimd_target_update(&t, 5, 230) == 5);                   /* aim back before the hold ran out: the hold restarts */
    CHECK(aimd_target_update(&t, -1, 230 + AIMD_HOLD_TICKS - 1) == 5);
    t.actor = 2; t.until = 0x10u;                                  /* the tick counter wraps: the hold runs out past zero */
    CHECK(aimd_target_update(&t, -1, 0xFFFFFFF5u) == 2);
    CHECK(aimd_target_update(&t, -1, 0x10u) == -1);
}

static void ram_guard(void) {
    CHECK(!aimd_ram_ok(8u << 20, 0));                              /* an empty blob */
    CHECK(aimd_ram_ok(AIMD_RAM_MIN + 109u * 1024u, 109u * 1024u)); /* an Elite, exactly at the boundary */
    CHECK(!aimd_ram_ok(AIMD_RAM_MIN + 109u * 1024u - 1u, 109u * 1024u));   /* one byte short of the 2 MB left past the blob */
    CHECK(!aimd_ram_ok(16u << 20, AIMD_BLOB_MAX + 1u));            /* a blob over the cap (marine_armored 211 KB) is never read */
    CHECK(aimd_ram_ok(16u << 20, AIMD_BLOB_MAX));
    CHECK(!aimd_ram_ok(0, 86u * 1024u));
}

static void slots(void) {
    aimd_slot_t s[AIMD_SLOTS];
    memset(s, 0, sizeof(s));
    CHECK(aimd_find(s, 11) == -1);
    CHECK(aimd_victim(s) == 0);                                    /* a free slot first */
    s[0].tag = 11; s[0].state = AIMD_LOADING; s[0].stamp = 1;
    CHECK(aimd_find(s, 11) == 0);
    CHECK(aimd_victim(s) == -1);                                   /* one blob loads at a time */
    s[0].state = AIMD_READY;
    CHECK(aimd_victim(s) == 1);
    s[1].tag = 22; s[1].state = AIMD_READY; s[1].stamp = 2;
    CHECK(aimd_victim(s) == 0);                                    /* both used: the least recently used */
    s[0].stamp = 3;
    CHECK(aimd_victim(s) == 1);
    s[1].state = AIMD_REFUSED;                                     /* a refused kind is a victim too, and still found (not asked again) */
    CHECK(aimd_find(s, 22) == 1);
    CHECK(aimd_victim(s) == 1);
    s[0].state = AIMD_LOADING;
    CHECK(aimd_victim(s) == -1);
    s[0].stamp = 0xFFFFFFFEu; s[1].stamp = 1u; s[0].state = AIMD_READY;   /* the stamp wraps: 0xFFFFFFFE is older than 1 */
    CHECK(aimd_victim(s) == 0);
}

static void chunks(void) {
    aimd_slot_t s = { .tag = 1, .size = 109u * 1024u, .state = AIMD_LOADING };
    uint32_t reads = 0, total = 0;
    for (uint32_t n; (n = aimd_chunk(&s)) != 0; ) {
        CHECK(n <= AIMD_CHUNK_BYTES);
        s.done += n; total += n; reads++;
        CHECK(reads < 100);
    }
    CHECK(total == s.size);
    CHECK(reads == (109u * 1024u + AIMD_CHUNK_BYTES - 1u) / AIMD_CHUNK_BYTES);   /* 14 frames for an Elite */
    CHECK(aimd_chunk(&s) == 0);
    s.size = 100; s.done = 0;                                      /* a blob under one chunk: one read */
    CHECK(aimd_chunk(&s) == 100);
    s.done = 101;                                                  /* done past size never underflows */
    CHECK(aimd_chunk(&s) == 0);
}

int main(void) {
    target_rule(); ram_guard(); slots(); chunks();
    if (fails) { printf("%d FAILED\n", fails); return 1; }
    puts("aimed_detail_test OK");
    return 0;
}
