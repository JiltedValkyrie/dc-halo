/* Host test for src/anim.c and src/fp_weapon.c (SH4ZAM's software back-end off the Dreamcast):
 *   gcc -std=gnu17 -Ithird_party/sh4zam/include -Isrc tests/anim_test.c src/anim.c src/fp_weapon.c -lm -o anim_test
 * Run from the repo root after python tools/assets/build_a10.py.  Expected bounds come from tools/assets/preview_anim.py (marine) and from
 * the same skinning in float in Python (the first-person gun and hands over the pistol's graph). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "anim.h"
#include "fp_weapon.h"

static int failures;
#define CHECK(c, ...) do { if (!(c)) { failures++; printf("FAIL: " __VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *slurp(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); *n = (size_t)ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = malloc(*n);
    if (fread(b, 1, *n, f) != *n) { free(b); b = NULL; }
    fclose(f);
    return b;
}

static const uint8_t *pak_find(const uint8_t *pak, uint32_t key, uint32_t *size) {
    uint32_t n;
    memcpy(&n, pak + 4, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t row[3];
        memcpy(row, pak + 8 + 12 * i, 12);
        if (row[0] == key) { *size = row[2]; return pak + row[1]; }
    }
    return NULL;
}

static const uint8_t *models_pak, *anims_pak;

typedef struct { const uint8_t *m; uint16_t nodes; uint32_t off[9], vcount; rig_t rig; const uint8_t *graph; anim_set_t set; } loaded_t;

static int load(loaded_t *l, uint32_t model_tag, uint32_t anims_key) {
    uint32_t msz, asz, gsz;
    l->m = pak_find(models_pak, model_tag, &msz);
    const uint8_t *map = pak_find(anims_pak, anims_key, &asz);
    if (!l->m || !map || memcmp(map, "DCAR", 4)) return -1;
    uint32_t antr;
    memcpy(&antr, map + 4, 4);
    l->graph = pak_find(anims_pak, 0x80000000u | antr, &gsz);
    memcpy(&l->nodes, l->m + 4, 2); memcpy(&l->vcount, l->m + 20, 4); memcpy(l->off, l->m + 36, sizeof(l->off));
    return (l->graph && !anim_set_init(&l->set, l->graph, gsz) && !rig_init(&l->rig, l->m + l->off[0], l->nodes, map + 12)) ? 0 : -1;
}

static void skinned_bounds(const loaded_t *l, const anim_mat_t *skin, float lo[3], float hi[3]) {
    for (int k = 0; k < 3; k++) { lo[k] = 1e9f; hi[k] = -1e9f; }
    for (uint32_t i = 0; i < l->vcount; i++) {
        const uint8_t *v = l->m + l->off[7] + 24 * i;
        float p[3], o[3];
        uint16_t w16;
        memcpy(p, v, 12); memcpy(&w16, v + 22, 2);
        unsigned n0 = v[20], n1 = v[21];
        float w = w16 / 32767.0f;
        if (n1 >= l->nodes) n1 = (unsigned)l->nodes - 1;
        for (int k = 0; k < 3; k++) {
            const float *a = skin[n0].elem, *b = skin[n1].elem;
            float a0 = a[k] * p[0] + a[3 + k] * p[1] + a[6 + k] * p[2] + a[9 + k];
            float a1 = b[k] * p[0] + b[3 + k] * p[1] + b[6 + k] * p[2] + b[9 + k];
            o[k] = a0 * w + a1 * (1 - w);
            if (o[k] < lo[k]) lo[k] = o[k];
            if (o[k] > hi[k]) hi[k] = o[k];
        }
    }
}

static void check_bounds(const char *what, const float lo[3], const float hi[3], const float elo[3], const float ehi[3]) {
    printf("%s: min %.3f %.3f %.3f max %.3f %.3f %.3f\n", what, lo[0], lo[1], lo[2], hi[0], hi[1], hi[2]);
    for (int k = 0; k < 3; k++)
        CHECK(fabsf(lo[k] - elo[k]) < 0.01f && fabsf(hi[k] - ehi[k]) < 0.01f, "%s differs from the reference on axis %d", what, k);
}

int main(int argc, char **argv) {
    size_t mn, an;
    models_pak = slurp(argc > 1 ? argv[1] : "assets_build/a10/models.pak", &mn);
    anims_pak = slurp(argc > 2 ? argv[2] : "assets_build/a10/anims.pak", &an);
    if (!models_pak || !anims_pak) { puts("FAIL: paks"); return 1; }

    /* the marine (model 420) over its graph, 'alert rifle move-front%0' frame 8: the same numbers preview_anim.py gives */
    loaded_t marine;
    CHECK(load(&marine, 420, 420) == 0, "marine load");
    int idx = anim_find(&marine.set, "alert rifle move-front%0");
    CHECK(idx >= 0, "marine animation");
    int alert_idle = anim_find(&marine.set, "alert rifle idle%0");
    CHECK(anim_find_related(&marine.set, alert_idle, "move-front") == idx,
          "marine movement must keep the alert rifle family");
    int stand_idle = anim_find(&marine.set, "stand rifle idle");
    CHECK(anim_find_related(&marine.set, stand_idle, "ar fire-1") ==
          anim_find(&marine.set, "stand rifle ar fire-1"), "marine rifle fire type");
    CHECK(anim_find_related(&marine.set, stand_idle, "fire-1") == -1,
          "ambiguous weapon fire must not choose another weapon type");
    anim_orient_t o[ANIM_MAX_NODES];
    anim_mat_t world[ANIM_MAX_NODES], skin[ANIM_MAX_NODES], root;
    anim_mat_identity(&root);
    anim_orient_base(&marine.set, idx, 8.0f, o);
    anim_world(&marine.set, o, &root, world);
    rig_skin(&marine.rig, world, skin);
    float lo[3], hi[3];
    static const float mlo[3] = { -0.098f, -0.152f, 0.003f }, mhi[3] = { 0.182f, 0.146f, 0.640f };
    skinned_bounds(&marine, skin, lo, hi);
    check_bounds("marine", lo, hi, mlo, mhi);

    /* the first-person pistol (model 2144) and hands (3115) over the pistol's graph: 'first-person idle' frame 0 */
    loaded_t gun, hands;
    CHECK(load(&gun, 2144, 2144) == 0, "gun load");
    CHECK(load(&hands, 3115, 0x40000000u | 2144) == 0, "hands load");
    int idle = anim_slot(&gun.set, ANIM_SLOT_IDLE);
    CHECK(idle >= 0 && idle == anim_find(&gun.set, "first-person idle"), "idle slot");
    anim_orient_base(&gun.set, idle, 0.0f, o);
    anim_world(&gun.set, o, &root, world);
    static const float glo[3] = { 0.115f, -0.027f, -0.121f }, ghi[3] = { 0.203f, -0.009f, -0.030f };
    static const float hlo[3] = { -0.066f, -0.147f, -0.156f }, hhi[3] = { 0.195f, 0.106f, -0.052f };
    rig_skin(&gun.rig, world, skin);
    skinned_bounds(&gun, skin, lo, hi);
    check_bounds("gun", lo, hi, glo, ghi);
    rig_skin(&hands.rig, world, skin);
    skinned_bounds(&hands, skin, lo, hi);
    check_bounds("hands", lo, hi, hlo, hhi);

    /* the state machine: ready -> idle on its own, a shot and a reload both return to idle, the push back springs back */
    fp_weapon_t *fp = malloc(sizeof(*fp));
    fp_init(fp, &gun.set);
    fp_message(fp, FP_MSG_READY);
    CHECK(fp->state == FP_STATE_READY, "ready state");
    for (int i = 0; i < 90; i++) fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
    CHECK(fp->state == FP_STATE_IDLE, "ready did not hand over to idle (state %d)", fp->state);
    fp_message(fp, FP_MSG_FIRE);
    CHECK(fp->state == FP_STATE_FIRE && fp->push_back_v > 0, "fire");
    float peak = 0;
    for (int i = 0; i < 60; i++) {
        fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
        if (fp->push_back > peak) peak = fp->push_back;
    }
    CHECK(fp->state == FP_STATE_IDLE && peak > 0.05f && fp->push_back == 0.0f, "fire did not settle (state %d, peak %.2f, push back %.2f)", fp->state, peak, fp->push_back);
    fp_message(fp, FP_MSG_RELOAD_FULL);
    CHECK(fp->state == FP_STATE_RELOAD_FULL, "reload");
    for (int i = 0; i < 100; i++) fp_update(fp, 1.0f / 30.0f, 0, 0, 0, 0, 0);
    CHECK(fp->state == FP_STATE_IDLE, "reload did not return to idle");
    for (int i = 0; i < 30; i++) fp_update(fp, 1.0f / 30.0f, 1.0f, 0, 0, 0, 0);   /* walking forward */
    CHECK(fp->moving_anim >= 0 && fp->position[0] > 0.5f, "moving overlay / position spring (%.2f)", fp->position[0]);
    anim_mat_t fw[ANIM_MAX_NODES];
    fp_build(fp, 8, &root, fw);
    rig_skin(&gun.rig, fw, skin);
    skinned_bounds(&gun, skin, lo, hi);
    CHECK(hi[0] > 0.1f && hi[0] < 0.4f && lo[2] > -0.3f && hi[2] < 0.1f, "the swaying gun left the view: x max %.3f, z %.3f..%.3f", hi[0], lo[2], hi[2]);
    free(fp);

    printf(failures ? "FAILED (%d)\n" : "ok\n", failures);
    return failures != 0;
}
