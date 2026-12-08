/* gcc -std=gnu17 -Wall -Wextra -Isrc -Ithird_party/SH4DER-PVR/third_party/sh4zam/include tests/cortana_flash_test.c src/fx.c -lm
 * Cortana's holo emitter flash (effe `cinematics\effects\cortana effects\cortana on off`, the one tag for emit up and emit down, hs effect_new):
 * one scripted instance (owner_kind 2) of the map's .att, started as level.c att_effect_start starts it and updated as att_script_update does.
 * Pins what the runtime draws: the part sprites are the `cortana projections` sheet (bitmap tag 1770, data 0 / 1), the particles appear within
 * the first 0.5 s, never more than the effect's 5 at once, and the one-shot emitter stops after its 1.5 s event (fx_emitter_done frees its slot).
 * usage: cortana_flash_test <map>.att <effe tag index>. Prints "cortana_flash_test: ok". */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fx.h"

static int failures;
#define CHECK(cond, ...) do { if (!(cond)) { failures++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint8_t *load(const char *path, uint32_t *size) {
    FILE *f = fopen(path, "rb");
    long n;
    uint8_t *b;
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END) != 0 || (n = ftell(f)) <= 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return NULL; }
    b = malloc((size_t)n);
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f);
    *size = (uint32_t)n;
    return b;
}

int main(int argc, char **argv) {
    static fx_emitters_t set;
    static fx_t fx;
    static fx_emitter_t em[32];
    uint32_t size = 0, tag;
    uint8_t *blob;
    int def = -1, first_tick = -1, max_live = 0, tagged_seen = 0, done_tick = -1;
    const float dt = 1.0f / 30.0f;
    if (argc != 3) { printf("usage: cortana_flash_test <map.att> <effe tag>\n"); return 2; }
    tag = (uint32_t)strtoul(argv[2], NULL, 10);
    blob = load(argv[1], &size);
    if (!blob) { printf("cannot read %s\n", argv[1]); return 2; }
    CHECK(fx_emitters_parse(&set, blob, size) == 0, "parse");
    set.emitter = em;
    set.emitter_count = 32;
    fx_init(&fx);
    fx_emitters_bind(&fx, &set);
    for (uint32_t d = 0; d < set.count[FX_ATT_INSTS]; d++)
        if (set.insts[d].owner_kind == 2 && set.effects[set.insts[d].effect].tag == tag) { def = (int)d; break; }
    CHECK(def >= 0, "no scripted instance of effe %lu in this BSP", (unsigned long)tag);
    if (def < 0) { printf("cortana_flash_test: FAILED\n"); return 1; }
    {
        const float pos[3] = { 0.0f, 0.0f, 0.0f };
        const float r[9] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f };
        memcpy(em[0].pos, pos, sizeof(pos));
        memcpy(em[0].r, r, sizeof(r));
        em[0].light[0] = em[0].light[1] = em[0].light[2] = 0.5f;
        em[0].rate_scale = 1.0f;
    }
    fx_emitter_start(&fx, &em[0], (unsigned)def);
    for (int f = 0; f < 120; f++) {
        int live = 0;
        fx_emitter_update(&fx, &em[0], 0, dt, 1);   /* level.c att_script_update: active 1 */
        fx_update(&fx, dt);
        for (int i = 0; i < FX_MAX; i++) {
            const fx_particle_t *p = &fx.p[i];
            if (!p->live || !p->tag) continue;
            live++;
            CHECK(p->tag == 1770u, "particle tag %lu, want the cortana projections sheet (1770)", (unsigned long)p->tag);
            CHECK(p->bitmap <= 1, "particle bitmap %u, the sheet has data 0 and 1", (unsigned)p->bitmap);
            CHECK(p->rgb[0] == 1.0f && p->rgb[1] == 1.0f && p->rgb[2] == 1.0f, "self illuminated tint white (part flags 520, bit 9)");
        }
        if (live > max_live) max_live = live;
        if (live > 0 && first_tick < 0) first_tick = f;
        if (live > 0) tagged_seen = 1;
        if (done_tick < 0 && fx_emitter_done(&fx, &em[0])) done_tick = f;
        if (done_tick >= 0 && f > done_tick + 1) break;
    }
    CHECK(tagged_seen, "no cortana projections particle drawn");
    CHECK(first_tick >= 0 && first_tick <= 15, "first particle at frame %d, want within 0.5 s", first_tick);
    CHECK(max_live >= 1 && max_live <= 5, "%d particles live at once, the effect's count is 5", max_live);
    CHECK(done_tick >= 40 && done_tick <= 50, "the one-shot emitter ended at frame %d, want its 1.5 s event (45 frames)", done_tick);
    printf("first particle frame %d, max live %d, done frame %d\n", first_tick, max_live, done_tick);
    free(blob);
    if (failures) { printf("cortana_flash_test: FAILED (%d)\n", failures); return 1; }
    printf("cortana_flash_test: ok\n");
    return 0;
}
