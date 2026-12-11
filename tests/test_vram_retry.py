"""F112: at the load a failed texture upload shrinks the largest world map one level and retries (fit_shrink_one), because fit_room reads the pool's total free bytes
and a fragmented pool passes it (b12 a30a / b30a: 'Texture upload failed ... 23 KB, 35 KB VRAM free')."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace")


class KeepLast(unittest.TestCase):
    def test_keep512_shrinks_last(self):
        """F-RADAR-512: her 512 pick gives way only when nothing else can."""
        at = LEVEL.index("static int fit_shrink_one(void) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        self.assertIn("if (e->flags & TEXCAP_F_KEEP512) {", body)
        self.assertIn("if (pick < 0) pick = keep;", body)


class VehicleHullsLast(unittest.TestCase):
    """Her Pelican report 2026-11-02 (Cortana's trace): fit_shrink_one took the Pelican's hull and bay first as the largest model maps. A vehicle hull map gives way
    after every other map (KEEP512 too) and never under VEHICLE_HULL_FLOOR; a10 too since her 2026-11-10 lift. fit_shrink_one compiled over stubs."""

    def test_names_and_a10(self):
        at = LEVEL.index("static int vehicle_hull_map(uint32_t tag) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        self.assertIn("const char *name = asset_tag_name(tag);", body)   # a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)
        for name in ("pelican\\\\\\\\bitmaps\\\\\\\\pelican\"", "pelican\\\\\\\\bitmaps\\\\\\\\pelican_bay\"", "warthog\\\\\\\\bitmaps\\\\\\\\warthog\""):
            self.assertIn(name.replace("\\\\\\\\", "\\\\"), body)
        self.assertIn("textures[entry].shrink_last=(uint8_t)vehicle_hull_map(entries[entry].tag);", LEVEL)

    def test_order(self):
        import os
        import shutil
        import subprocess
        import tempfile
        at = LEVEL.index("static int fit_shrink_one(void) {")
        fn = LEVEL[at:LEVEL.index("\n}\n", at) + 3]
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        src = """#include <stdio.h>
#include <stdint.h>
#define FIT_MIN_SIDE 64
#define VEHICLE_HULL_FLOOR 256
#define TEXCAP_F_KEEP512 8
typedef struct { uint32_t tag, offset, size; uint16_t w, h, side; uint8_t fmt, flags, mips, data_index; uint16_t height; uint8_t pad[8]; } pak_texture;
typedef struct { uint32_t hash; int16_t owner; uint16_t refs; } tex_share_t;   /* tex_dedup.h (upload once, 5db13719): no row shares here, so fit_shrink_one halves it */
typedef struct { void *mem; int tried; uint8_t shrink_ok, shrink_last; tex_share_t sh; } gpu_texture;
static pak_texture entries[4];
static gpu_texture textures[4];
static uint32_t entry_count = 4, fit_levels, fit_saved;
static uint32_t fit_rows;   /* level.c fit_shrink_one: the VRAM LEDGER rows this load (#466), at most FIT_ROWS_MAX */
#define FIT_ROWS_MAX 8u
static int cinema_mode;     /* level.c: no cutscene here, so the ledger row prints */
static const char *asset_tag_name(uint32_t i) { (void)i; return "tex"; }   /* assets.c: the tag's name for the ledger row */
static int pvr_free_valid;
static char slot[4];
static void render_drain(void) {}
static void pvr_mem_free(void *p) { (void)p; }
static void *upload_texture(const pak_texture *e) { return &slot[e - entries]; }
static void make_headers(gpu_texture *t, const pak_texture *e) { (void)t; (void)e; }
static int upload_dma_miss(void) { return 0; }   /* level.c: the copy to VRAM happened */
static unsigned texcap_drop(uint32_t *size, uint16_t *side, uint8_t *mips, uint8_t *dropped, uint8_t flags, uint16_t height, unsigned limit) {
    (void)flags; (void)height; if (*side > limit) { *side /= 2; *size /= 4; (*mips)--; (*dropped)++; return 1; } return 0;
}
""" + fn + """
static void set(int i, unsigned side, int ok, int last, int keep) {
    entries[i].side = (uint16_t)side; entries[i].size = side * side / 2u; entries[i].flags = (uint8_t)(4 | (keep ? TEXCAP_F_KEEP512 : 0)); entries[i].mips = 9; entries[i].height = 0;
    textures[i].mem = &slot[i]; textures[i].shrink_ok = (uint8_t)ok; textures[i].shrink_last = (uint8_t)last;
}
int main(void) {
    set(0, 128, 1, 0, 0);   /* a world map */
    set(1, 512, 1, 1, 0);   /* the Warthog hull at 512 (a KEEP512-free 512 would upload at 256; the floor is what is tested) */
    set(2, 256, 1, 1, 0);   /* the Pelican hull at 256 */
    set(3, 256, 1, 0, 1);   /* a KEEP512 map */
    for (int k = 0; k < 8; k++) { int r = fit_shrink_one(); printf("%d %u %u %u %u@N@", r, entries[0].side, entries[1].side, entries[2].side, entries[3].side); }
    return 0;
}
""".replace("@N@", "\\n")
        with tempfile.TemporaryDirectory() as tmp:
            c, exe = Path(tmp) / "fs.c", Path(tmp) / "fs.exe"
            c.write_text(src)
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", str(c), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True, check=True).stdout.split("\n")
        # the VRAM LEDGER fit rows (#466, level.c fit_shrink_one): one per successful shrink, pinned exactly and in order (the ledger line precedes its order row)
        ledger = [r for r in out if r.startswith("VRAM LEDGER")]
        self.assertEqual(ledger, [
            "VRAM LEDGER: fit tex 128 -> 64 px, 8192 -> 2048 B",
            "VRAM LEDGER: fit tex 256 -> 128 px, 32768 -> 8192 B",
            "VRAM LEDGER: fit tex 128 -> 64 px, 8192 -> 2048 B",
            "VRAM LEDGER: fit tex 512 -> 256 px, 131072 -> 32768 B",
            "VRAM LEDGER: fit tex 256 -> 128 px, 32768 -> 8192 B",
            "VRAM LEDGER: fit tex 256 -> 128 px, 32768 -> 8192 B",
            "VRAM LEDGER: fit tex 128 -> 64 px, 8192 -> 2048 B",
            "VRAM LEDGER: fit tex 128 -> 64 px, 8192 -> 2048 B",
        ])
        rows = [tuple(int(v) for v in r.split()) for r in out if r.strip() and not r.startswith("VRAM LEDGER")]
        self.assertEqual(rows, [
            (1, 64, 512, 256, 256),    # the world map first, though the hulls are larger
            (1, 64, 512, 256, 128),    # world at FIT_MIN_SIDE: then KEEP512
            (1, 64, 512, 256, 64),
            (1, 64, 256, 256, 64),     # only then a hull, down to the floor
            (1, 64, 128, 256, 64),     # the final resort (nothing else gives): the hulls under the floor, largest first, as the old order would
            (1, 64, 128, 128, 64),
            (1, 64, 64, 128, 64),
            (1, 64, 64, 64, 64)])      # never an upload failure the old order would not have had

    def test_a10_takes_the_new_order(self):
        """vehicle_hull_map has no map gate since her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry: a10's hulls give way last as on every map."""
        at = LEVEL.index("static int vehicle_hull_map(uint32_t tag) {")
        self.assertNotIn("MAP_A10", LEVEL[at:at + 200])
        fn = LEVEL[LEVEL.index("static int fit_shrink_one(void) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertEqual(fn.count("textures[i].shrink_last"), 1)   # the only new branch: off when the flag is 0


class VramRetry(unittest.TestCase):
    def test_a_failed_load_upload_shrinks_and_retries(self):
        at = LEVEL.index("static gpu_texture *texture_for_scope(int entry, int scope) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        loop = "for (int guard = 0; upload_ladder_on(t, entry) && guard < 16 && fit_shrink_one(); guard++)"
        self.assertIn(loop, body)
        self.assertLess(body.index("fit_room((entries[entry].size + 31) & ~31u)"), body.index(loop))
        self.assertLess(body.index(loop), body.index("prof_upload_fails++;"))   # before the failure is counted


class XfarShrinks(unittest.TestCase):
    """her rule (2026-11-01): XFAR cross-quads are never the thing that loses; the world maps shrink until the quad and its reserve fit"""

    def test_the_cross_quad_makes_room_before_it_is_skipped(self):
        at = LEVEL.index("static void xfar_load_cross_quads(void) {")
        body = LEVEL[at:LEVEL.index("\n}\n", at)]
        loop = "for (int guard = 0; guard < 32 && h16[0] == 1 && pvr_mem_available() < bytes + XFAR_VRAM_RESERVE && fit_shrink_one(); guard++) {}"
        self.assertIn(loop, body)
        self.assertLess(body.index(loop), body.index("VRAM under XFAR_VRAM_RESERVE"))
        self.assertIn("!(c->mem = xfar_vram_alloc(bytes))", body)
        helper = LEVEL[LEVEL.index("static pvr_ptr_t xfar_vram_alloc(size_t bytes) {"):]
        self.assertIn("fit_shrink_one(); guard++) p = pvr_mem_malloc(bytes);", helper[:300])


if __name__ == "__main__":
    unittest.main()
