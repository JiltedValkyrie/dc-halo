"""F-HEAD-DEFAULTS (her go 2026-11-27): a marine / crewman with no variant takes a head among the generic ones, as OpenCE objects.c:5116-5136, not always the first (__base).

HOW: the real level.c block perm_pick_resolve .. region_permutation is sliced into a host harness with a model_t of the fields it reads, and fed the permutation tables of the
baked marine, marine_armored and crewman (tools dump of assets_build/a10 + a30 models.pak, 2026-11-27) and a boulder (no variant number to choose). OpenCE: objects.c:5034-5044
(NONE: variant number < 100, not flagged), :5068-5072 (a variant with no match falls to variant 0), :5090-5113 (object_determine_variant_number), :5116-5136 (the object's choice)."""
import os
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")

HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
typedef struct { const uint8_t *data; uint32_t off[4]; uint32_t perms, regions; uint8_t perm_choice; } model_t;
@@SLICE@@
typedef struct { const char *name; int v; unsigned flags; } P;
typedef struct { unsigned first, count; } R;
static uint8_t blob[8192];
static model_t build(const R *r, unsigned nr, const P *p, unsigned np) {
    memset(blob, 0, sizeof blob);
    model_t m; m.perm_choice = 0; m.data = blob; m.off[1] = 0; m.off[2] = 512; m.perms = np; m.regions = nr;
    for (unsigned i = 0; i < nr; i++) { uint16_t f = (uint16_t)r[i].first, c = (uint16_t)r[i].count; memcpy(blob + i * 40 + 32, &f, 2); memcpy(blob + i * 40 + 34, &c, 2); }
    for (unsigned i = 0; i < np; i++) { uint32_t fl = p[i].flags; int16_t v = (int16_t)p[i].v; memcpy(blob + 512 + i * 48 + 40, &fl, 4); memcpy(blob + 512 + i * 48 + 44, &v, 2); }
    return m;
}
/* the baked tables (name, variant number, flags): regions are arms / head / legs ... as the tag's order */
static const P marine_p[] = { {"__base",0,0}, {"arms_full_sleeve-100",100,0}, {"arms_full_sleeve-19",19,0}, {"__base",0,0}, {"charles",10,0}, {"chris_boony",11,0}, {"fred",12,0},
    {"marcus_boony",13,0}, {"marcus_cap",101,0}, {"matt_boony",14,0}, {"paul_boony",15,0}, {"rob",16,0}, {"rob_bandana",17,0}, {"shiek_bandana",18,0}, {"sgt_johnson head",100,0},
    {"__base",0,0}, {"__base",0,0} };
static const R marine_r[] = { {0,3}, {3,12}, {15,1}, {16,1} };
static const P crew_p[] = { {"__base",0,0}, {"__base",0,0}, {"head_charles",10,0}, {"head_chris",11,0}, {"head_matt",12,0}, {"head_rob",13,0}, {"head_shiek",14,0}, {"__base",0,0}, {"__base",0,0} };
static const R crew_r[] = { {0,1}, {1,6}, {7,1}, {8,1} };
static const P rock_p[] = { {"a",0,0}, {"b",0,0}, {"c",0,0}, {"d",0,0}, {"e",0,0} };
static const R rock_r[] = { {0,5} };
static int key(unsigned variant, unsigned seed) { return (int)((variant & 0xFFFF) | (seed << 16)); }
int main(void) {
    int fail = 0;
    model_t mm = build(marine_r, 4, marine_p, 17);
    perm_pick_reset();
    unsigned heads[32] = {0}, base_head = 0;
    for (unsigned seed = 1; seed <= 4000; seed++) {
        const unsigned h = region_permutation(&mm, 3, 12, key(0, seed));
        const unsigned arms = region_permutation(&mm, 0, 3, key(0, seed));
        if (h != region_permutation(&mm, 3, 12, key(0, seed)) || arms != region_permutation(&mm, 0, 3, key(0, seed))) { printf("FAIL unstable %u\n", seed); fail = 1; }
        if (h < 3 || h > 14 || h == 8 || h == 14) { printf("FAIL head %u out of the generic ones at seed %u\n", h, seed); fail = 1; }
        if (arms == 2 && h != 3) { printf("FAIL full sleeve (variant 19) with head %u at seed %u: the object's variant has no head, __base\n", h, seed); fail = 1; }
        if (arms != 0 && arms != 2) { printf("FAIL arms %u\n", arms); fail = 1; }
        heads[h]++;
    }
    for (unsigned k = 3; k <= 13; k++) if (k != 8) printf("marine head perm %u: %u\n", k, heads[k]);
    for (unsigned k = 4; k <= 13; k++) if (k != 8 && !heads[k]) { printf("FAIL marine head perm %u never chosen\n", k); fail = 1; }
    base_head = heads[3];
    if (base_head < 1000 || base_head > 3500) { printf("FAIL __base %u of 4000 (about half the full sleeves plus a tenth of the rest expected)\n", base_head); fail = 1; }
    if (region_permutation(&mm, 3, 12, key(0, 0)) != 3) { printf("FAIL seed 0 keeps the first\n"); fail = 1; }
    if (region_permutation(&mm, 3, 12, key(100, 7)) != 14 || region_permutation(&mm, 0, 3, key(100, 7)) != 1) { printf("FAIL leader 100\n"); fail = 1; }
    if (region_permutation(&mm, 3, 12, key(101, 7)) != 8) { printf("FAIL leader 101\n"); fail = 1; }
    if (region_permutation(&mm, 3, 12, key(13, 7)) != 7) { printf("FAIL variant 13 -> marcus_boony\n"); fail = 1; }
    if (region_permutation(&mm, 0, 3, key(13, 7)) != 0) { printf("FAIL variant 13: the arms have none, variant 0\n"); fail = 1; }
    /* a stale cache (a new map's blob at the old address, no reset): the pick is bounded by the model's own table, never a read past it */
    {
        const unsigned old_pick = region_permutation(&mm, 3, 12, key(0, 5));
        model_t sm = build(crew_r, 4, crew_p, 9);   /* the same blob address, now the crewman */
        const unsigned stale = region_permutation(&sm, 1, 6, key(0, 5));
        if (stale >= sm.perms) { printf("FAIL stale cache returned %u past %u perms (it held %u)\n", stale, sm.perms, old_pick); fail = 1; }
        perm_pick_reset();
        const unsigned fresh = region_permutation(&sm, 1, 6, key(0, 5));
        if (fresh < 1 || fresh > 6) { printf("FAIL fresh pick %u\n", fresh); fail = 1; }
    }
    model_t cm = build(crew_r, 4, crew_p, 9);
    perm_pick_reset();
    unsigned ch[16] = {0};
    for (unsigned seed = 1; seed <= 3000; seed++) ch[region_permutation(&cm, 1, 6, key(0, seed))]++;
    for (unsigned k = 1; k <= 6; k++) { printf("crew head perm %u: %u\n", k, ch[k]); if (!ch[k]) { printf("FAIL crewman head %u never chosen\n", k); fail = 1; } }
    model_t rm = build(rock_r, 1, rock_p, 5);
    perm_pick_reset();
    for (unsigned seed = 1; seed <= 50; seed++) if (region_permutation(&rm, 0, 5, key(0, seed)) != 0) { printf("FAIL a rock changed\n"); fail = 1; break; }
    for (unsigned i = 0; i < PERM_PICK_CACHE; i++) if (perm_pick_cache[i].data) { printf("FAIL a model with nothing to choose took a cache way\n"); fail = 1; break; }
    if (rm.perm_choice != 1 || mm.perm_choice != 2 || cm.perm_choice != 2) { printf("FAIL perm_choice %u %u %u\n", rm.perm_choice, mm.perm_choice, cm.perm_choice); fail = 1; }
    printf(fail ? "FAIL\n" : "PASS\n");
    return fail;
}
'''


def slice_block():
    a = LEVEL.index("#define PERM_PICK_REGIONS 8")
    b = LEVEL.index("static unsigned region_permutation(", a)
    b = LEVEL.index("\n}\n", b) + 3
    return LEVEL[a:b]


class HeadDefaults(unittest.TestCase):
    def test_host_harness(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("no host gcc")
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "head.c"
            src.write_text(HARNESS.replace("@@SLICE@@", slice_block()), encoding="utf-8")
            exe = Path(tmp) / "head.exe"
            r = subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", str(src), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertTrue(out.stdout.rstrip().endswith("PASS"), out.stdout)

    def test_wiring(self):
        # the cache is cleared with the models and bounded by the model's own table (Parity 2026-11-27: a new map's models[] may sit at the old addresses)
        unload = LEVEL[LEVEL.index("static void unload_models(void) {"):]
        self.assertIn("perm_pick_reset();", unload[:400])
        self.assertIn("e->pick[r] < m->perms", LEVEL)
        free_model = LEVEL[LEVEL.index("static void free_model(model_t *m) {"):]
        self.assertIn("perm_pick_reset();", free_model[:300])   # aimed / xfar / female / level models are all freed here and reloaded mid-map at the same address (Parity)
        self.assertEqual(LEVEL.count("perm_pick_reset();"), 5)   # free_model + unload_models + the three models[] callocs
        self.assertIn("e[way].data != m->data", LEVEL)
        self.assertIn("perm_has_choice(m) ? 2 : 1", LEVEL)   # decided once per model: no cache way for a grunt, an elite, a rock
        self.assertIn("#define PERM_PICK_CACHE 64", LEVEL)
        self.assertIn("uint8_t no_dynlight, perm_seed;", LEVEL)   # the byte after no_dynlight: placement_t stays 164 B (the _Static_assert)
        self.assertEqual(len(re.findall(r"region_permutation\(m, first(?:_perm)?, (?:perm_)?count, pl_variant_key\(pl\)\)", LEVEL)), 2)
        for text in ("p->perm_seed=(uint8_t)(a->id%255u+1u);", "p->perm_seed=(uint8_t)(c->actor_id%255u+1u);", "p->perm_seed=(uint8_t)(a->object_index%255u+1u);",
                     'model_marker(m, "head", pl_variant_key(pl), &node, &marker)', 'model_marker(m,"head",pl_variant_key(p),&node,&marker)'):
            self.assertIn(text, LEVEL)
        # every placement that draws a character passes its key: no draw_regions / region_permutation call is left with a bare pl->variant
        self.assertEqual(LEVEL.count("pl_variant_key(pl)"), 8)   # 5 draw_regions (the SHADOW MAP vehicle capture's draw went with it, 2026-12-02) + the shown permutation + the head marker + the gallery's permutation (the gallery's own draw_regions keep pl->variant: seed 0)
        self.assertNotRegex(LEVEL, r"region_permutation\([^;]*pl->variant\)")

    def test_departure_row(self):
        tracker = (ROOT / "docs" / "plans" / "FEATURE_GAPS.md").read_text(encoding="utf-8")
        self.assertIn("F-HEAD-DEFAULTS", tracker)


if __name__ == "__main__":
    unittest.main()
