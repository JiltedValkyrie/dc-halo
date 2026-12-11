/* tests/profile_save_test.c (GitHub #23 / #33): src/profile_save.h, the permanent PROFILE on two VMU files. Run by tests/test_profile_save.py.
 * Pins: the 64 byte file and its crc scope, sanitising, load of none / one / two / bad files, the generation compare (wrap, equal), the alternate write target (never the newest good file),
 * an interrupted write that tears the target and leaves the other file whole, one write for a find and the achievements it triggers, the no-interrupt lock (every leave path refused while a write
 * is armed, released by success, failure and no card), debug_cheating and the mode gate refusing everything, retries at save points. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define PRF_MP_MAPS_ALL 0x1FFFFFu   /* F-MP-MAPS-U32: the 21 retail match maps (profile.h, MAP_MP_RETAIL_COUNT; a Map Pack row never counts, #589), bit 16 up needs the wide mask */
#include "profile_save.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)

enum { CARD_OK, CARD_FAIL, CARD_TEAR, CARD_NONE };
typedef struct { uint8_t data[2][PRF_READ_CAP]; unsigned size[2]; int has[2]; int mode, writes, last_slot; } card_t;

static int card_read(void *user, int slot, uint8_t *buf, unsigned cap) {
    card_t *c = user;
    if (c->mode == CARD_NONE || !c->has[slot]) return -1;
    const unsigned n = c->size[slot] < cap ? c->size[slot] : cap;
    memcpy(buf, c->data[slot], n);
    return (int)n;
}
static int card_write(void *user, int slot, const uint8_t *buf, unsigned n) {
    card_t *c = user;
    c->writes++;
    c->last_slot = slot;
    if (c->mode == CARD_NONE || c->mode == CARD_FAIL) return -1;
    memset(c->data[slot], 0, PRF_READ_CAP);   /* the package pads to the block */
    memcpy(c->data[slot], buf, n);
    c->size[slot] = PRF_READ_CAP;
    c->has[slot] = 1;
    if (c->mode == CARD_TEAR) { c->data[slot][PRF_HEADER_BYTES + 1] ^= 0x5a; return -1; }   /* half written: the data block is garbage */
    return 0;
}

static prf_state_t boot(card_t *c) { prf_state_t s; prf_load(&s, card_read, c); return s; }
static void save_now(prf_state_t *s, card_t *c) { s->saving_drawn = 1; prf_frame(s, card_write, c); }

int main(void) {
    card_t card;
    memset(&card, 0, sizeof(card));
    CHECK(PRF_FILE_BYTES == 64 && PRF_HEADER_BYTES + PRF_BODY_MAX == 64);
    CHECK(PRF_SKULL_MASK == 0x7fu && PRF_ACH_MASK == 0x7fffffffu && PRF_OTHERS_MASK == 0x5fffffffu && PRF_ACH_COUNT == 31 && PRF_A_TWOHEADS == 30);   /* #473: bit 30 Two Heads; It's Thinking (29) is not in the others */

    /* pack / unpack, the crc scope (version | pad | used | generation | body) */
    {
        prf_t p, q;
        uint8_t f[PRF_FILE_BYTES];
        uint32_t gen = 0;
        memset(&p, 0, sizeof(p));
        p.ach = 0x00000005u; p.skulls_found = 0x05u; p.skulls_selected = 0x01u; p.wins[0] = 3; p.wins[3] = 255;
        CHECK(prf_pack(&p, 77u, f) == 64);
        CHECK(!memcmp(f, "HPRF", 4) && f[4] == PRF_VERSION && f[6] == PRF_BODY_BYTES);
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && gen == 77u);
        CHECK(q.skulls_found == 0x05u && q.skulls_selected == 0u && q.wins[0] == 3 && q.wins[3] == 255);   /* #119: selected is not saved */
        CHECK(f[PRF_HEADER_BYTES + 8] == 0 && f[PRF_HEADER_BYTES + 9] == 0);
        CHECK((q.ach >> PRF_A_SKULL0 & 0x7fu) == 0x05u);   /* the skull rows follow the found mask */
        CHECK(q.ach & 0x5u);
        for (unsigned i = 0; i < PRF_HEADER_BYTES + PRF_BODY_BYTES; i++) {   /* a flipped bit anywhere in the covered bytes, the magic or the crc is refused */
            uint8_t g[PRF_FILE_BYTES];
            memcpy(g, f, 64);
            g[i] ^= 0x01u;
            prf_t t;
            uint32_t tg;
            CHECK(prf_unpack(&t, &tg, g, 64) != 0);
        }
        { prf_t t; uint32_t tg; CHECK(prf_unpack(&t, &tg, f, PRF_HEADER_BYTES + PRF_BODY_BYTES - 1) != 0); }   /* short */
        { uint8_t g[PRF_FILE_BYTES]; memcpy(g, f, 64); g[4] = 2; prf_t t; uint32_t tg; CHECK(prf_unpack(&t, &tg, g, 64) != 0); }   /* another version */
        { uint8_t g[PRF_FILE_BYTES]; memcpy(g, f, 64); g[6] = 60; prf_t t; uint32_t tg; CHECK(prf_unpack(&t, &tg, g, 64) != 0); }   /* used larger than the file allows */
    }
    /* a hand edited file with a good crc is clamped */
    {
        prf_t p, q;
        uint8_t f[PRF_FILE_BYTES];
        uint32_t gen;
        memset(&p, 0, sizeof(p));
        p.ach = 0xffffffffu; p.skulls_found = 0xffffffffu; p.skulls_selected = 0xffffffffu;
        memset(f, 0, sizeof(f));
        prf_put32(f + 16, p.ach); prf_put32(f + 20, p.skulls_found); prf_put32(f + 24, p.skulls_selected);   /* written raw, past prf_pack's own masks */
        memcpy(f, PRF_MAGIC, 4); f[4] = PRF_VERSION; f[6] = PRF_BODY_BYTES; prf_put32(f + 12, 9u); prf_put32(f + 8, prf_file_crc(f, PRF_BODY_BYTES));
        CHECK(prf_unpack(&q, &gen, f, 64) == 0);
        CHECK(q.ach == PRF_ACH_MASK && q.skulls_found == PRF_SKULL_MASK && q.skulls_selected == 0u);   /* #119: an old file's selected bits are ignored */
        memset(f + 16, 0, 12);
        prf_put32(f + 20, 0x02u); prf_put32(f + 24, 0xffu); prf_put32(f + 8, prf_file_crc(f, PRF_BODY_BYTES));
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && q.skulls_selected == 0u && q.skulls_found == 0x02u);   /* an old file with a skull selected loads with none */
    }

    /* #51 F-PROFILE-ACH2: a b1 / b2 profile (used 16, 64 B file) must still load: ach, skulls and wins kept, ach2 and the mp masks 0; used 20 carries ach2 only */
    {
        uint8_t f[PRF_FILE_BYTES];
        prf_t q;
        uint32_t gen = 0;
        memset(f, 0, sizeof(f));
        memcpy(f, PRF_MAGIC, 4); f[4] = PRF_VERSION; f[6] = 16; prf_put32(f + 12, 41u);
        prf_put32(f + 16, 0x00000005u); prf_put32(f + 20, 0x05u); prf_put32(f + 24, 0x01u); f[28] = 3; f[31] = 255;   /* offset 24 = the selected bits of an old file */
        prf_put32(f + 32, 0xffffffffu); f[36] = 0xffu;   /* bytes past used 16 are not covered by the crc and not read */
        prf_put32(f + 8, prf_file_crc(f, 16));
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && gen == 41u);
        CHECK((q.ach & 5u) == 5u && q.skulls_found == 0x05u && q.skulls_selected == 0u && q.wins[0] == 3 && q.wins[3] == 255);
        CHECK(q.ach2 == 0 && q.mp_modes == 0 && q.mp_maps == 0);
        memset(f, 0, sizeof(f));
        memcpy(f, PRF_MAGIC, 4); f[4] = PRF_VERSION; f[6] = 20; prf_put32(f + 12, 42u); prf_put32(f + 32, 0x00000203u); f[36] = 0x1fu;   /* used 20: ach2 yes, masks no */
        prf_put32(f + 8, prf_file_crc(f, 20));
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && q.ach2 == 0x203u && q.mp_modes == 0);
        /* the newest build writes used 26 and round trips ach2 and the two masks (mp_maps is u32 at 22) */
        prf_t p;
        memset(&p, 0, sizeof(p));
        p.ach2 = 0x2003u; p.mp_modes = 0x05u; p.mp_maps = 0x10101u;
        CHECK(prf_pack(&p, 5u, f) == 64 && f[6] == 26 && f[40] == 1u && f[41] == 0u);
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && q.ach2 == 0x2003u && q.mp_modes == 0x05u && q.mp_maps == 0x10101u);
        prf_put32(f + 32, 0xffffffffu); f[36] = 0xffu; prf_put32(f + 38, 0xffffffffu); prf_put32(f + 8, prf_file_crc(f, 26));   /* hand edited: clamped */
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && q.ach2 == PRF_ACH2_MASK && (q.mp_modes == PRF_MP_MODES_ALL || q.ach2 == PRF_ACH2_MASK) && q.mp_maps == PRF_MP_MAPS_ALL);
        /* a b3 file (used 24) holds the 16 bit mask: read as is, high bits 0 */
        memset(f, 0, sizeof(f));
        memcpy(f, PRF_MAGIC, 4); f[4] = PRF_VERSION; f[6] = 24; prf_put32(f + 12, 43u); f[36] = 0x01u; f[38] = 0x01u; f[39] = 0x80u; f[40] = 0xffu; f[41] = 0xffu;   /* bytes 24,25 of the body are past used 24: not read */
        prf_put32(f + 8, prf_file_crc(f, 24));
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && q.mp_modes == 1u && q.mp_maps == 0x8001u);
    }
    /* ach2 rows: prf_unlock2 gate, toast code, once; prf_mp_win: Lock and Load, the type's row, Full House after all five types, Grand Tour after every map */
    {
        prf_state_t s;
        prf_default(&s);
        CHECK(!prf_unlock2(&s, 0, PRF_A2_OUTPOST0) && s.p.ach2 == 0);   /* not allowed here */
        CHECK(prf_unlock2(&s, 1, PRF_A2_OUTPOST0) && s.p.ach2 == 1u && s.write_pending);
        CHECK(prf_toast_pop(&s) == (int)(PRF_A2_BASE + 1u) && !prf_unlock2(&s, 1, PRF_A2_OUTPOST0));
        prf_cheat(&s);
        CHECK(!prf_unlock2(&s, 1, 1) && !prf_mp_win(&s, 1, 0, 0));   /* debug_cheating refuses */
        prf_default(&s);
        CHECK(prf_mp_win(&s, 1, 0, 3) && (s.p.ach2 >> PRF_A2_MP_WIN & 1u) && (s.p.ach2 >> (PRF_A2_MP0 + 1) & 1u) && s.p.mp_modes == 1u && s.p.mp_maps == 8u);
        CHECK(!(s.p.ach2 >> PRF_A2_MP_FULLHOUSE & 1u));
        for (unsigned m = 1; m < PRF_MP_MODES; m++) prf_mp_win(&s, 1, m, 3);
        CHECK(s.p.mp_modes == PRF_MP_MODES_ALL && (s.p.ach2 >> PRF_A2_MP_FULLHOUSE & 1u) && !(s.p.ach2 >> PRF_A2_MP_GRAND & 1u));
        for (unsigned map = 0; map < 20; map++) prf_mp_win(&s, 1, 0, map);
        CHECK(!(s.p.ach2 >> PRF_A2_MP_GRAND & 1u) && s.p.mp_maps == 0xFFFFFu);   /* 20 of 21: no Grand Tour yet */
        CHECK(prf_mp_win(&s, 1, 0, 20) && s.p.mp_maps == 0x1FFFFFu);
        CHECK(!prf_mp_win(&s, 1, 0, 21) && s.p.mp_maps == 0x1FFFFFu);   /* a Map Pack row (21): refused by the clamp */
        CHECK((s.p.mp_maps & PRF_MP_MAPS_ALL) == PRF_MP_MAPS_ALL && (s.p.ach2 >> PRF_A2_MP_GRAND & 1u));
        CHECK(!prf_mp_win(&s, 0, 1, 1));   /* a campaign / OUTPOST gate refuses MP rows */
    }

    /* the generation compare: signed, wrap safe, equal is not newer */
    CHECK(prf_gen_newer(2, 1) && !prf_gen_newer(1, 2) && !prf_gen_newer(5, 5));
    CHECK(prf_gen_newer(0u, 0xffffffffu) && !prf_gen_newer(0xffffffffu, 0u));
    CHECK(prf_gen_newer(3u, 0xfffffffeu));

    /* load: no card, no files, one file, two files */
    {
        prf_state_t s;
        card.mode = CARD_NONE;
        CHECK(prf_load(&s, card_read, &card) == 0 && s.newest_slot == PRF_NO_FILE && s.p.ach == 0 && prf_target(&s) == 0);
        card.mode = CARD_OK;
        memset(card.has, 0, sizeof(card.has));
        CHECK(prf_load(&s, card_read, &card) == 0 && s.generation == 0 && prf_target(&s) == 0);   /* first write goes to HALOPROF */
        CHECK(prf_load(&s, NULL, NULL) == 0);
    }

    /* alternate writes: A, B, A, B; the target is never the newest good file */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        int expect = 0;
        for (unsigned bit = 0; bit < 4; bit++) {
            CHECK(prf_unlock(&s, 1, bit) == 1 && s.write_pending && !prf_leave_ok(&s));
            CHECK(prf_frame(&s, card_write, &card) == 0 && card.writes == (int)bit);   /* SAVING... not drawn yet: no write */
            save_now(&s, &card);
            CHECK(card.writes == (int)bit + 1 && card.last_slot == expect && !s.write_pending && s.generation == bit + 1u && s.newest_slot == expect);
            expect ^= 1;
        }
        prf_state_t t = boot(&card);
        CHECK(t.generation == 4u && t.p.ach == 0xfu && t.newest_slot == 1 && prf_target(&t) == 0);
        /* corrupt either file: the other loads */
        card_t bad = card;
        bad.data[1][PRF_HEADER_BYTES] ^= 0xffu;
        t = boot(&bad);
        CHECK(t.newest_slot == 0 && t.generation == 3u && t.p.ach == 0x7u && prf_target(&t) == 1);   /* the older file: loses only the newest unlock */
        bad = card;
        bad.data[0][PRF_HEADER_BYTES] ^= 0xffu;
        t = boot(&bad);
        CHECK(t.newest_slot == 1 && t.generation == 4u && t.p.ach == 0xfu && prf_target(&t) == 0);   /* the bad (non-newest) one is the next target */
        bad.data[1][PRF_HEADER_BYTES] ^= 0xffu;
        t = boot(&bad);
        CHECK(prf_load(&t, card_read, &bad) == 0 && t.p.ach == 0 && t.newest_slot == PRF_NO_FILE);   /* both bad: defaults */
        /* generation wrap: A = 0xffffffff, B = 0 (B is newer); A = 5, B = 5 (A wins) */
        card_t w;
        memset(&w, 0, sizeof(w));
        prf_t p;
        memset(&p, 0, sizeof(p));
        uint8_t f[PRF_FILE_BYTES];
        p.ach = 1; prf_pack(&p, 0xffffffffu, f); memcpy(w.data[0], f, 64); w.size[0] = 64; w.has[0] = 1;
        p.ach = 3; prf_pack(&p, 0u, f); memcpy(w.data[1], f, 64); w.size[1] = 64; w.has[1] = 1;
        t = boot(&w);
        CHECK(t.newest_slot == 1 && t.p.ach == 3u && t.generation == 0u);
        p.ach = 1; prf_pack(&p, 5u, f); memcpy(w.data[0], f, 64);
        p.ach = 3; prf_pack(&p, 5u, f); memcpy(w.data[1], f, 64);
        t = boot(&w);
        CHECK(t.newest_slot == 0 && t.p.ach == 1u && prf_target(&t) == 1);   /* equal generation: HALOPROF wins */
        /* the generation itself wraps on a write */
        t.generation = 0xffffffffu; t.newest_slot = 0;
        CHECK(prf_unlock(&t, 1, 7) == 1);
        save_now(&t, &w);
        CHECK(t.generation == 0u && t.newest_slot == 1 && !t.write_pending);   /* 0xffffffff + 1 wraps to 0, and that is the newer one */
    }

    /* an interrupted write: the torn file is the target, the other still holds the older profile; the unlock stays in RAM and is retried */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        prf_unlock(&s, 1, 0); save_now(&s, &card);   /* HALOPROF gen 1 */
        prf_unlock(&s, 1, 1); save_now(&s, &card);   /* HALOPRF2 gen 2 */
        card.mode = CARD_TEAR;
        CHECK(prf_unlock(&s, 1, 2) == 1);
        save_now(&s, &card);
        CHECK(!s.write_pending && s.dirty && s.fails == 1 && s.p.ach == 7u && s.generation == 2u && s.newest_slot == 1);   /* the lock released, the bit kept, the retry pending */
        prf_state_t t = boot(&card);
        CHECK(t.p.ach == 3u && t.generation == 2u);   /* the older but whole file loads: the earlier unlocks survive */
        card.mode = CARD_OK;
        CHECK(prf_save_point(&s, 0) == 1 && s.write_pending);   /* a save point re-arms */
        save_now(&s, &card);
        t = boot(&card);
        CHECK(!s.dirty && s.fails == 0 && t.p.ach == 7u && t.generation == 3u);
    }

    /* the lock: failure and no card release it too; no card never blocks; save points retry once, then wait for a menu */
    {
        memset(&card, 0, sizeof(card));
        card.mode = CARD_NONE;
        prf_state_t s = boot(&card);
        CHECK(prf_unlock(&s, 1, 3) == 1 && !prf_try_leave(&s) && s.held);
        CHECK(prf_flush(&s, card_write, &card) == -1);   /* a loop with no frame hook flushes */
        CHECK(prf_leave_ok(&s) && s.dirty && s.p.ach == 8u);   /* no card: nothing written, the bit stays in RAM, nothing blocks */
        CHECK(prf_take_held(&s) == 1 && prf_take_held(&s) == 0);
        card.mode = CARD_FAIL;
        for (int i = 0; i < PRF_MAX_FAILS - 1; i++) { CHECK(prf_save_point(&s, 0) == 1); prf_flush(&s, card_write, &card); CHECK(prf_leave_ok(&s)); }
        CHECK(s.fails == PRF_MAX_FAILS);
        CHECK(prf_save_point(&s, 0) == 0);   /* in play: given up until a menu */
        CHECK(prf_save_point(&s, 1) == 1);   /* a menu page still tries */
        card.mode = CARD_OK;
        CHECK(prf_flush(&s, card_write, &card) == 0 && !s.dirty && s.fails == 0 && s.p.ach == 8u);
        CHECK(prf_save_point(&s, 1) == 0 && prf_flush(&s, card_write, &card) == 0);   /* nothing dirty: nothing armed, nothing written */
        const int w = card.writes;
        prf_flush(&s, card_write, &card);
        CHECK(card.writes == w);
    }

    /* every leave path asks prf_try_leave: refused while armed (and remembered), open when written */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        prf_unlock(&s, 1, 5);
        for (int path = 0; path < 5; path++) CHECK(!prf_try_leave(&s));   /* pause open, menu back, quit to title, level change / complete, skull page */
        CHECK(!prf_take_held(&s));
        save_now(&s, &card);
        for (int path = 0; path < 5; path++) CHECK(prf_try_leave(&s));
        CHECK(prf_leave_ok(&s));
    }

    /* ONE write for a find and the achievements it triggers; toasts in order */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        for (unsigned bit = 0; bit < PRF_A_SKULL0; bit++) s.p.ach |= 1u << bit;   /* every direct row earned, as a loaded profile */
        s.p.ach |= 1u << PRF_A_PARADOX;   /* Time Paradox is a direct row too (#49); It's Thinking asks for it */
        s.p.ach |= 1u << PRF_A_TWOHEADS;   /* #473: and so does Two Heads are Better than One (her yes) */
        for (unsigned k = 0; k < PRF_SKULLS - 1; k++) s.p.skulls_found |= 1u << k;
        prf_derive(&s.p);
        CHECK(!(s.p.ach & (1u << PRF_A_HEADHUNTER)) && !(s.p.ach & (1u << PRF_A_THINKING)));
        CHECK(prf_find(&s, 1, PRF_SKULLS - 1) == 1);
        CHECK(s.p.ach & (1u << (PRF_A_SKULL0 + PRF_SKULLS - 1)) && s.p.ach & (1u << PRF_A_HEADHUNTER) && s.p.ach & (1u << PRF_A_THINKING));
        CHECK(prf_toast_pop(&s) == (int)(PRF_TOAST_SKULL | (PRF_SKULLS - 1)));   /* SKULL FOUND first */
        CHECK(prf_toast_pop(&s) == PRF_A_SKULL0 + PRF_SKULLS);                    /* then that skull's row (id 27), Headhunter (28), It's Thinking (29) */
        CHECK(prf_toast_pop(&s) == PRF_A_HEADHUNTER + 1);
        CHECK(prf_toast_pop(&s) == PRF_A_THINKING + 1);
        CHECK(prf_toast_pop(&s) == 0);
        CHECK(s.write_pending && s.toast_n == 0);
        save_now(&s, &card);
        CHECK(card.writes == 1);   /* ONE block write for all of it */
        CHECK(prf_find(&s, 1, 0) == 0 && prf_unlock(&s, 1, 0) == 0 && !s.write_pending);   /* once only: no toast, no write */
        CHECK(prf_unlock(&s, 1, PRF_A_SKULL0) == 0 && prf_unlock(&s, 1, PRF_A_THINKING) == 0 && prf_unlock(&s, 1, PRF_A_PARADOX) == 0);   /* the derived rows are never set directly; Time Paradox is earned once, then no more */
        { memset(&card, 0, sizeof(card)); prf_state_t t = boot(&card); CHECK(prf_unlock(&t, 1, PRF_A_PARADOX) == 1 && prf_toast_pop(&t) == PRF_A_PARADOX + 1 && !(t.p.ach & (1u << PRF_A_THINKING))); }   /* the derived rows are never set directly */
    }

    /* #473 Two Heads: a file written before it (ach under the old 0x3fffffff mask, the same 26 byte body, one 64 B file) loads with bit 30 clear, keeps every earned row incl. It's Thinking, and
     * nothing is derived again for it; the row is direct (prf_unlock), once only, counts toward It's Thinking, and a new file carries it back through a save and a load */
    {
        uint8_t f[PRF_FILE_BYTES];
        prf_t q;
        uint32_t gen = 0;
        memset(f, 0, sizeof(f));
        memcpy(f, PRF_MAGIC, 4); f[4] = PRF_VERSION; f[6] = PRF_BODY_BYTES; prf_put32(f + 12, 12u);
        prf_put32(f + 16, 0x3fffffffu); prf_put32(f + 20, 0x7fu);   /* every old row earned, as the previous build wrote it */
        prf_put32(f + 8, prf_file_crc(f, PRF_BODY_BYTES));
        CHECK(PRF_BODY_BYTES == 26 && PRF_FILE_BYTES == 64);   /* the format did not grow */
        CHECK(prf_unpack(&q, &gen, f, 64) == 0 && gen == 12u);
        CHECK(q.ach == 0x3fffffffu && !(q.ach >> PRF_A_TWOHEADS & 1u) && (q.ach >> PRF_A_THINKING & 1u));   /* bit 30 clear, It's Thinking kept */
        prf_derive(&q);
        CHECK(q.ach == 0x3fffffffu);   /* derive only sets: nothing is taken, nothing new appears */

        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        for (unsigned bit = 0; bit < PRF_A_SKULL0; bit++) s.p.ach |= 1u << bit;
        s.p.ach |= 1u << PRF_A_PARADOX;
        s.p.skulls_found = PRF_SKULL_MASK;
        prf_derive(&s.p);
        CHECK((s.p.ach >> PRF_A_HEADHUNTER & 1u) && !(s.p.ach >> PRF_A_THINKING & 1u));   /* every other row but Two Heads: not yet */
        CHECK(prf_unlock(&s, 0, PRF_A_TWOHEADS) == 0);   /* the mode gate (a skull ON) still refuses it */
        CHECK(prf_unlock(&s, 1, PRF_A_TWOHEADS) == 1);
        CHECK(prf_toast_pop(&s) == PRF_A_THINKING + 1);   /* bit order: It's Thinking (30) ... */
        CHECK(prf_toast_pop(&s) == PRF_A_TWOHEADS + 1);   /* ... then Two Heads (31) */
        CHECK(prf_toast_pop(&s) == 0);
        CHECK((s.p.ach >> PRF_A_THINKING & 1u) && (s.p.ach >> PRF_A_TWOHEADS & 1u));
        CHECK(prf_unlock(&s, 1, PRF_A_TWOHEADS) == 0 && s.toast_n == 0);   /* once only */
        save_now(&s, &card);
        CHECK(card.writes == 1);
        prf_state_t t = boot(&card);
        CHECK(t.p.ach == s.p.ach && (t.p.ach >> PRF_A_TWOHEADS & 1u));   /* the new bit survives a save and a load */
    }

    /* the campaign finish: Finish the Fight, the difficulty row and every lower one, the wins count */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        CHECK(prf_finish(&s, 1, 3) == 1);
        CHECK((s.p.ach >> PRF_A_FINISH & 0x1fu) == 0x1fu && s.p.wins[3] == 1 && s.p.wins[0] == 0);
        CHECK(s.toast_n == 5);
        save_now(&s, &card);
        CHECK(prf_finish(&s, 1, 0) == 1 && s.p.wins[0] == 1);   /* a new Easy finish only counts the win: a write, no new toast */
        CHECK(s.toast_n == 5);
        s.p.wins[1] = 255;
        save_now(&s, &card);
        CHECK(prf_finish(&s, 1, 1) == 0 && s.p.wins[1] == 255);   /* saturated: nothing changed, no write armed */
        CHECK(prf_finish(&s, 1, 4) == 0);
    }

    /* the mode gate and debug_cheating refuse everything */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        CHECK(prf_unlock(&s, 0, 1) == 0 && prf_find(&s, 0, 1) == 0 && prf_finish(&s, 0, 1) == 0 && prf_select(&s, 0, 1) == 0);
        CHECK(s.p.ach == 0 && !s.write_pending && !s.dirty && s.toast_n == 0);
        prf_find(&s, 1, 0); save_now(&s, &card);
        while (prf_toast_pop(&s)) {}
        prf_cheat(&s);   /* TELEPORT, NEXT LEVEL, GIVE *, LIFT, VIS, THEATRE, GODMODE, FREEZE AI, perception, ALL SKULLS FOUND, the unlocked DEBUG page */
        CHECK(prf_unlock(&s, 1, 1) == 0 && prf_find(&s, 1, 1) == 0 && prf_finish(&s, 1, 0) == 0 && prf_select(&s, 1, 1) == 0);
        CHECK(s.p.skulls_found == 1u && !s.write_pending && !s.dirty && s.toast_n == 0 && card.writes == 1);
        CHECK(s.debug_cheating == 1);   /* it stays set for the session */
    }

    /* the player page (#119): the selection is session only; nothing is written when it changes or the page is left, a new boot has none selected, found skulls stay */
    {
        memset(&card, 0, sizeof(card));
        prf_state_t s = boot(&card);
        prf_find(&s, 1, 0); prf_find(&s, 1, 1); save_now(&s, &card);
        const int w = card.writes;
        CHECK(prf_select(&s, 1, 0x7fu) == 1 && s.p.skulls_selected == 0x03u);   /* never an unfound skull */
        CHECK(prf_select(&s, 1, 0x02u) == 1 && prf_select(&s, 1, 0x02u) == 0);
        CHECK(card.writes == w && !s.write_pending && !s.dirty && !s.select_dirty);   /* toggling writes nothing and arms nothing */
        CHECK(prf_leave_page(&s) == 1 && !s.write_pending && !s.held);          /* leaving the page closes at once */
        prf_state_t t = boot(&card);
        CHECK(t.p.skulls_selected == 0u && t.p.skulls_found == 0x03u);          /* a boot: none selected, both still found */
        /* a locked profile still switches a skull OFF, never ON */
        prf_cheat(&s);
        CHECK(prf_select(&s, 1, 0x03u) == 0 && s.p.skulls_selected == 0x02u);   /* ON refused */
        CHECK(prf_select(&s, 1, 0x00u) == 1 && s.p.skulls_selected == 0u);      /* OFF allowed */
    }

    /* the toast queue is bounded */
    {
        prf_state_t s;
        prf_default(&s);
        for (int i = 0; i < PRF_TOAST_MAX + 5; i++) prf_toast(&s, 1);
        CHECK(s.toast_n == PRF_TOAST_MAX);
    }

    printf("profile_save: %d failures\n", failures);
    return failures != 0;
}
