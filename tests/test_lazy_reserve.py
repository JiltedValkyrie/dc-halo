"""Lazy VRAM reserve ladder (bug report b8, a30 UPFAIL flood): host test of level.c lazy_reserve_decide (copied out of the source) and source pins on its use. Run from tests/."""
import re
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which("gcc") or shutil.which("cc")


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


HARNESS = r"""
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define FIT_SLACK (192u * 1024u)
typedef struct { uint32_t tag, size; } pak_texture;
typedef struct { void *mem; int tried; } gpu_texture;
static pak_texture entries[8];
static gpu_texture textures[8];
static uint32_t entry_count;
static int cinema_mode;
static uint32_t card_vram;
static const char *names[8];
static const char *asset_tag_name(uint32_t tag) { return names[tag]; }
static size_t pvr_mem_available(void) { return 1000u * 1024u; }
static uint32_t env_lazy;   /* #186: the model spheres' bytes (level.c env_lazy_bytes) */
static uint32_t env_lazy_bytes(void) { return env_lazy; }
static uint32_t holo_flip;   /* #279: the holo displays' 4-frame flipbooks (level.c holo_flip_reserve_bytes) */
static uint32_t holo_flip_reserve_bytes(void) { return holo_flip; }
static uint8_t vram_copy_rows;   /* level.c: the VRAM COPY rows, reset with the ladder */
%s
static void set(uint32_t i, const char *name, uint32_t kb) { names[i] = name; entries[i].tag = i; entries[i].size = kb * 1024u; textures[i].mem = NULL; textures[i].tried = 0; entry_count = i + 1; }
int main(void) {
    int bad = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %%d: %%s\n", __LINE__, #c); bad++; } } while (0)
    entry_count = 0;
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* nothing lazy: the old slack */
    set(0, "effects\\particles\\flash\\bitmaps\\sparks", 100);
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* under the slack: the slack */
    set(1, "weapons\\assault rifle\\fp\\bitmaps\\a", 150);
    CHECK(lazy_reserve_decide() == 250u * 1024u);                    /* between: the sum */
    set(2, "scenery\\rocks\\bitmaps\\r", 900);
    CHECK(lazy_reserve_decide() == 250u * 1024u);                    /* world maps never count */
    set(3, "effects\\particles\\solid\\bitmaps\\big", 900);
    CHECK(lazy_reserve_decide() == LAZY_RESERVE_MAX);                /* capped */
    textures[3].mem = (void *)1;
    CHECK(lazy_reserve_decide() == 250u * 1024u);                    /* resident ones are not lazy */
    textures[1].tried = 1;
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* a failed or preloaded one is not asked again */
    textures[1].tried = 0;
    cinema_mode = 1;
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* cutscenes: as before */
    cinema_mode = 0;
    CHECK(LAZY_EXTRA == lazy_reserve - FIT_SLACK);
    env_lazy = 15u * 1024u;
    CHECK(lazy_reserve_decide() == 265u * 1024u);                    /* #186: the chrome spheres join the effects' and weapons' sum */
    cinema_mode = 1;
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* cutscenes: as before */
    cinema_mode = 0;
    env_lazy = 0;
    holo_flip = 23u * 1024u;
    CHECK(lazy_reserve_decide() == 273u * 1024u);                    /* #279: the flipbooks sit beside the sum */
    textures[3].mem = NULL;
    CHECK(lazy_reserve_decide() == LAZY_RESERVE_MAX + 23u * 1024u);  /* #279: and beside the cap, never under it */
    textures[3].mem = (void *)1;
    cinema_mode = 1;
    CHECK(lazy_reserve_decide() == FIT_SLACK);                       /* cutscenes: as before */
    cinema_mode = 0;
    holo_flip = 0;
    if (!bad) printf("lazy reserve ok\n");
    return bad;
}
"""


CARDS_CALL = chr(10) + "    load_cards();"


def extract():
    level = read("src/level.c")
    head = re.search(r"#define LAZY_RESERVE_MAX.*?\nstatic uint8_t lazy_vram_rows;[^\n]*\n", level, re.S)
    body = re.search(r"\nstatic uint32_t lazy_reserve_decide\(void\) \{.*?\n    return lazy_reserve;\n\}\n", level, re.S)
    assert head and body, "lazy_reserve_decide not found in level.c"
    return head.group(0) + body.group(0)


class LazyReserveTest(unittest.TestCase):
    @unittest.skipUnless(CC, "no C compiler")
    def test_ladder_on_the_host(self):
        with tempfile.TemporaryDirectory() as t:
            src = Path(t) / "lazy.c"
            src.write_text(HARNESS % extract(), encoding="utf-8")
            exe = Path(t) / "lazy.exe"
            subprocess.run([CC, "-std=gnu17", "-O2", "-Wall", "-Wextra", str(src), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(out.returncode, 0, out.stdout)
            self.assertIn("lazy reserve ok", out.stdout)

    def test_level_orders_and_uses_it(self):
        level = read("src/level.c")
        # tree cross-quads before ship cards, both after the reserve is decided, fit_room keeps the reserve
        self.assertRegex(level, r"lazy_reserve_decide\(\);[^\n]*\n\s*xfar_load_cross_quads\(\);[^\n]*\n\s*(?:ram_step_row\(RAM_STEP_CROSS_QUADS\);\n\s*)?(?:#if SHADERS_TEST\n\s*ng_pictures_load\(\);\n#endif\n\s*)?load_cards\(\);")   # a RAM STEP row (ram_priority.h) and the SHADERS_TEST pictures load may sit between them
        self.assertIn("fit_room(lazy_reserve)", level)
        self.assertIn("#define XFAR_VRAM_RESERVE (96u * 1024u)", level)   # a cross-quad is 7.4 KB, 16 at most: the reserve must never be what drops them (2026-10-30: 256 KB lost them on b30 b40 c10 c40 d20)
        self.assertIn("XFAR: cross-quad skipped (tag", level)   # the serial line says why when one is skipped
        self.assertNotIn("XFAR_VRAM_RESERVE + LAZY_EXTRA", level)   # the tree cross-quads must load: only the object / ship cards pay the reserve
        self.assertIn("CARD_VRAM_RESERVE) + LAZY_EXTRA", level)

    def test_campaign_vehicle_sound_first(self):
        level = read("src/level.c")
        self.assertIn("camp_vs_early", level)
        self.assertRegex(level, r"campaign_mode && !firefight_mode && \(vehicle_ready \|\| mp_level_vehicles_present\(\)\)\) \{")   # F15.a: a match knows its vehicles from vehicles.bin (the stub is 0 in the campaign ELF)
        self.assertIn("!camp_vs_early && (vehicle_ready || campaign_mode)", level)

    def test_animation_failures_are_named(self):
        level = read("src/level.c")
        self.assertIn("ANIM graph %lu (%s) not loaded", level)
        self.assertIn('printf("ANIM pak: %s%s\\n"', level)

    def test_outpost_trees_and_rocks_are_xfar_only(self):
        """User ruling 2026-10-28: OUTPOST / FIREFIGHT trees and rocks are the real mesh only inside FF_XFAR_MESH_WU, then the XFAR card / hand-cut rock; no OBJECT DISTANCE slider."""
        level = read("src/level.c")
        self.assertIn("#define FF_XFAR_MESH_WU 0.0f", level)
        self.assertIn("return firefight_mode ? FF_XFAR_MESH_WU : object_reach();", level)
        self.assertIn("far_scenery(pl) && xfar_near_reach() < xfar_reach();", level)
        self.assertIn("(m->xquad || m->xfar) && xfar_on(m, pl)) { *fades = 1; return FF_XFAR_MESH_WU; }", level)
        self.assertIn("(!campaign_mode && !firefight_mode) || cinema_mode || gallery_on || !models", level)
        ff = level[level.index("static int load_assets_firefight(const char *name) {"):]
        ff = ff[:ff.index('load_phase("fit room");')]
        self.assertLess(ff.index("load_models(name) < 0) return -1;"), ff.index("xfar_load_meshes();"))
        self.assertLess(ff.index("xfar_load_cross_quads();"), ff.index("preload_model_textures(0);"))
        self.assertLess(ff.index("preload_model_textures(0);"), ff.index("lazy_reserve_decide();"))
        self.assertIn("firefight_mode && !cinema_mode && models[i].xquad) continue;", level)   # no near tree texture in OUTPOST
        self.assertLess(ff.index("lazy_reserve_decide();"), ff.index(CARDS_CALL))
        self.assertIn("VRAM LEDGER: end of load", ff)
        self.assertIn("XFAR cross-quads %lu/%lu meshes %lu/%lu", level)

    def test_xfar_has_its_own_vertex_share(self):
        """a30 b8 follow-up: near meshes spending the 12000-vertex object budget must not drop the far cards; XFAR keeps a bounded allowance per pass."""
        level = read("src/level.c")
        self.assertIn("#define XFAR_VERTEX_SHARE 1800u", level)
        self.assertIn("xfar_share_left = XFAR_VERTEX_SHARE;", level)
        self.assertIn("if (!inside && (verts_left <= reserve || !xfar_share_left))", level)
        self.assertIn("xfar_share_left = xfar_share_left > used ? xfar_share_left - used : 0;", level)
        self.assertIn("budget skip %lu  SXFAR %lu  reach: mesh %.0f xfar %.0f clip %.0f wu", level)   # the campaign VERBOSE row

    def test_host_folders_carry_the_xfar_paks(self):
        bm = read("tools/assets/build_map.py")
        self.assertIn('"models_x.pak", "cross_quads.pak"', bm)
        self.assertNotIn('"impostors.pak", ', bm)   # DEPRECATED 2026-10-29: the host folders no longer carry the impostor pak


if __name__ == "__main__":
    unittest.main()
