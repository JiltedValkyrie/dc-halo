/* tests/mp_deathvox_test.c (F15.y, her order 2026-11-03): src/mp_deathvox.h against OpenCE units/unit_dialogue.c:733-809 (the death vocalization) and
 * objects/damage.c:1309-1316, :2133-2145 (recent_body_damage). Run by tests/test_mp_deathvox.py. */
#include <stdio.h>
#include "mp_deathvox.h"

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b) ((a) - (b) < 1e-4f && (b) - (a) < 1e-4f)

static aivox_t vox;   /* large (the unit records): static */

static void table(int with_female, int female_ready) {
    memset(&vox, 0, sizeof(vox));
    vox.loaded = 1;
    /* male: 14 quiet -> tag 235, 15 16 18 19 -> 236 (the cyborg_mp udlg); female: 14 -> F+0, 15 18 19 -> F+1, 16 -> F+2 */
    static const struct { uint32_t tag; uint8_t voc; } m[] = { { 235, 14 }, { 236, 15 }, { 236, 16 }, { 236, 18 }, { 236, 19 } };
    static const struct { uint32_t tag; uint8_t voc; } f[] = { { 0x4D440000u, 14 }, { 0x4D440001u, 15 }, { 0x4D440002u, 16 }, { 0x4D440001u, 18 }, { 0x4D440001u, 19 } };
    strcpy(vox.voices[0].block, MP_DV_BLOCK_MALE); vox.voices[0].first = 0; vox.voices[0].count = 5; vox.voices[0].ready = 1;
    for (int i = 0; i < 5; i++) { vox.slots[i].tag = m[i].tag; vox.slots[i].voc = m[i].voc; vox.slots[i].exact = 1; }
    vox.voice_count = 1; vox.slot_count = 5;
    if (with_female) {
        strcpy(vox.voices[1].block, MP_DV_BLOCK_FEMALE); vox.voices[1].first = 5; vox.voices[1].count = 5; vox.voices[1].ready = (uint8_t)female_ready;
        for (int i = 0; i < 5; i++) { vox.slots[5 + i].tag = f[i].tag; vox.slots[5 + i].voc = f[i].voc; vox.slots[5 + i].exact = 1; }
        vox.voice_count = 2; vox.slot_count = 10;
    }
}

static void wire_test(void) {   /* F-MP-GUEST-VOICES: every death cry crosses the wire as itself; not told is quiet */
    const int vocs[] = { AIVOX_VOC_DEATH_QUIET, AIVOX_VOC_DEATH_VIOLENT, MP_DV_VOC_FALLING, AIVOX_VOC_DEATH_INSTANT, AIVOX_VOC_DEATH_FLYING };
    for (unsigned i = 0; i < sizeof vocs / sizeof *vocs; i++) { const unsigned c = mp_dv_wire(vocs[i]); CHECK(c && c < 8u && mp_dv_unwire(c) == vocs[i]); }
    CHECK(mp_dv_unwire(0) == AIVOX_VOC_DEATH_QUIET && mp_dv_unwire(7) == AIVOX_VOC_DEATH_QUIET);
}

int main(void) {
    wire_test();
    /* the vocalization: falling first, then instantaneous (flying), then not severe (quiet), then instant / violent */
    CHECK(mp_dv_voc(1, 1, 1, 1) == MP_DV_VOC_FALLING);
    CHECK(mp_dv_voc(0, 1, 1, 1) == AIVOX_VOC_DEATH_FLYING);
    CHECK(mp_dv_voc(0, 0, 1, 0) == AIVOX_VOC_DEATH_QUIET);   /* the headshot of an unhurt unit is still quiet (:800 before :806) */
    CHECK(mp_dv_voc(0, 0, 1, 1) == AIVOX_VOC_DEATH_INSTANT);
    CHECK(mp_dv_voc(0, 0, 0, 1) == AIVOX_VOC_DEATH_VIOLENT);
    CHECK(MP_DV_VOC_FALLING == 16 && AIVOX_VOC_DEATH_QUIET == 14 && AIVOX_VOC_DEATH_VIOLENT == 15 && AIVOX_VOC_DEATH_INSTANT == 18 && AIVOX_VOC_DEATH_FLYING == 19);

    /* the recent damage: a full body, one hit of 0.3, held 2 s, then 1/60 a tick */
    mp_dv_track_t t;
    mp_dv_reset_all(&t);
    CHECK(!mp_dv_severe(&t, 0));                    /* an unhurt player killed in one blow: quiet */
    mp_dv_sample(&t, 0, 1.0f);
    CHECK(t.recent[0] == 0.0f && t.timer[0] == MP_DV_NO_TIMER);
    mp_dv_sample(&t, 0, 0.7f);
    CHECK(NEAR(t.recent[0], 0.3f) && t.timer[0] == 0);
    CHECK(mp_dv_severe(&t, 0));                     /* 0.3 already taken: the kill (the 0.7 left) is severe */
    for (int k = 0; k < MP_DV_DECAY_TICKS - 1; k++) mp_dv_sample(&t, 0, 0.7f);
    CHECK(NEAR(t.recent[0], 0.3f));                 /* no decay for 2 s (damage.c:2153) */
    mp_dv_sample(&t, 0, 0.7f);
    CHECK(NEAR(t.recent[0], 0.3f - MP_DV_DECAY));
    for (int k = 0; k < 6; k++) mp_dv_sample(&t, 0, 0.7f);
    CHECK(NEAR(t.recent[0], 0.3f - 7.0f * MP_DV_DECAY));
    CHECK(!mp_dv_severe(&t, 0));                    /* 0.183 left of the 0.3: min(1, 0.183 + 0.7) > 0.7 + 0.2 is false */
    {   /* the exact :782 test with the clamp: recent + hit, at most 1, against hit + 0.2 */
        const float r = t.recent[0] + t.body[0];
        CHECK(mp_dv_severe(&t, 0) == ((r > 1.0f ? 1.0f : r) > t.body[0] + MP_DV_SEVERE));
    }
    for (int k = 0; k < 200; k++) mp_dv_sample(&t, 0, 0.7f);
    CHECK(t.recent[0] == 0.0f && t.timer[0] == MP_DV_NO_TIMER);   /* decayed away: the timer stops (:2143-2145) */
    CHECK(!mp_dv_severe(&t, 0));
    /* two hits sum, at most 1; a full body again (the respawn) is a new unit */
    mp_dv_sample(&t, 0, 0.2f);
    mp_dv_sample(&t, 0, 0.05f);
    CHECK(NEAR(t.recent[0], 0.5f + 0.15f) && t.timer[0] == 0);
    CHECK(mp_dv_severe(&t, 0));                     /* min(1, 0.65 + 0.05) > 0.25 */
    mp_dv_sample(&t, 0, 0.0f);
    CHECK(NEAR(t.recent[0], 0.7f));
    t.recent[0] = 0.9f; t.body[0] = 0.5f;
    mp_dv_sample(&t, 0, 0.1f);
    CHECK(t.recent[0] == 1.0f);                     /* at most 1 (damage.c:1315) */
    mp_dv_sample(&t, 0, 1.0f);
    CHECK(t.recent[0] == 0.0f && t.body[0] == 1.0f && t.timer[0] == MP_DV_NO_TIMER);
    /* a health pack (a rise below full): the body moves up, no damage */
    mp_dv_sample(&t, 3, 0.4f);
    const float before = t.recent[3];
    mp_dv_sample(&t, 3, 0.6f);
    CHECK(t.recent[3] <= before && NEAR(t.body[3], 0.6f));
    /* out of range players are ignored */
    mp_dv_sample(&t, MP_MAX_PLAYERS, 0.0f);
    mp_dv_sample(&t, -1, 0.0f);
    CHECK(!mp_dv_severe(&t, MP_MAX_PLAYERS));

    /* the voices: female body -> female block when it is resident, else the male one; no table -> none */
    table(1, 1);
    CHECK(mp_dv_voice(&vox, 0) == 0);
    CHECK(mp_dv_voice(&vox, 1) == 1);
    CHECK(vox.slots[mp_dv_slot(&vox, 1, AIVOX_VOC_DEATH_QUIET)].tag == 0x4D440000u);
    CHECK(vox.slots[mp_dv_slot(&vox, 1, MP_DV_VOC_FALLING)].tag == 0x4D440002u);
    CHECK(vox.slots[mp_dv_slot(&vox, 1, AIVOX_VOC_DEATH_FLYING)].tag == 0x4D440001u);
    CHECK(vox.slots[mp_dv_slot(&vox, 0, AIVOX_VOC_DEATH_QUIET)].tag == 235u);
    CHECK(vox.slots[mp_dv_slot(&vox, 0, MP_DV_VOC_FALLING)].tag == 236u);   /* the udlg's own falling slot: deathviolent */
    CHECK(mp_dv_slot(&vox, 0, AIVOX_VOC_PAIN_MAJOR) == -1);                  /* no pain: the Chief has none in CE */
    CHECK(mp_dv_slot(&vox, 5, AIVOX_VOC_DEATH_QUIET) == -1 && mp_dv_slot(&vox, -1, AIVOX_VOC_DEATH_QUIET) == -1);
    table(1, 0);
    CHECK(mp_dv_voice(&vox, 1) == 0);   /* the female block did not fit (sfx_preload_block): her body uses the male voice */
    table(0, 0);
    CHECK(mp_dv_voice(&vox, 1) == 0);   /* no Halo 2 map at bake: male only */
    table(1, 1);
    vox.voices[0].ready = 0;
    CHECK(mp_dv_voice(&vox, 0) == -1 && mp_dv_voice(&vox, 1) == 1);   /* the male block did not fit: a male body is silent, never the female cry (her order 11-04) */
    table(0, 0);
    vox.voices[0].ready = 0;
    CHECK(mp_dv_voice(&vox, 0) == -1 && mp_dv_voice(&vox, 1) == -1);
    vox.voices[0].ready = 1; vox.loaded = 0;
    CHECK(mp_dv_voice(&vox, 0) == -1);

    /* the pan: aivox.c pan_of (right of the listener > 128, left < 128, ahead 128, shrunk inside 3 wu) */
    const aivox_listener_t l = { { 0, 0, 0 }, { 0, -1, 0 }, { 1, 0, 0 } };
    const float ahead[3] = { 10, 0, 0 }, rgt[3] = { 0, -10, 0 }, lft[3] = { 0, 10, 0 }, near_r[3] = { 0, -1.5f, 0 };
    CHECK(mp_dv_pan(ahead, &l, 10.0f) == 128);
    CHECK(mp_dv_pan(rgt, &l, 10.0f) == 128 + 95);   /* 0.75 * 127 = 95.25 */
    CHECK(mp_dv_pan(lft, &l, 10.0f) == 128 - 95);
    CHECK(mp_dv_pan(near_r, &l, 1.5f) == 128 + 48);   /* half of it at 1.5 of 3 wu: 47.6 */

    printf("mp_deathvox: %d failures\n", failures);
    return failures != 0;
}
