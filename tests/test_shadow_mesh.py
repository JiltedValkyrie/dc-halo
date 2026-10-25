"""Mesh shadow volumes (src/shadow_mesh.c, OBJECT SHADOWS WORLD SERIES; docs/CAMPAIGN_PRESENTATION.md "World Series shadows"): the portable weld, lit
triangles, walls and extrusion on the host, and the level.c wiring."""
import unittest
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from test_depth_cues import LEVEL, ROOT, build_and_run, function


class HostTests(unittest.TestCase):
    def test_shadow_mesh(self):
        self.assertIn("shadow_mesh_test: ok", build_and_run("shadow_mesh_test.c", ["shadow_mesh.c", "shadow.c"]))


    def test_human_head_receiver_weights_and_hair(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        draw = function("draw_part")
        start = draw.index("            int head = 0;")
        end = draw.index("            const uint32_t cmd = head ? 0 : receiver_cmd;", start)
        # Compile the actual classification block and model mask builder, with a tiny model fixture.
        source = r"""
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include "shadow.h"
typedef struct {
    uint8_t *data;
    uint32_t off[9];
    uint16_t nodes;
    uint8_t shadow_crew, shadow_johnson, shadow_hostile, shadow_lifepod, shadow_hero;
    uint64_t ws_head_nodes;
} model_t;
""" + function("shadow_model_flags") + r"""
static int classify(uint64_t clear_head, const uint8_t *src) {
    const unsigned a = 0, b = 1, cc = 2;
""" + draw[start:end] + r"""
    return head;
}
int main(void) {
    uint8_t nodes[20 * 44] = {0};
    for (int i = 0; i < 20; i++) { int16_t parent = -1; memcpy(nodes + i * 44, &parent, 2); }
    int16_t parent = 12; memcpy(nodes + 16 * 44, &parent, 2);
    model_t m = { .data = nodes, .nodes = 20 };
    shadow_model_flags(&m, "characters\\crewman\\crewman");
    assert(m.ws_head_nodes == ((UINT64_C(1) << 12) | (UINT64_C(1) << 16)));
    uint8_t v[3 * 24] = {0};
    for (int i = 0; i < 3; i++) { uint16_t w = 32767; v[i*24+20] = 6; v[i*24+21] = 255; memcpy(v+i*24+22, &w, 2); }
    assert(!classify(m.ws_head_nodes, v)); /* body */
    v[20] = 12; assert(classify(m.ws_head_nodes, v)); /* primary head */
    uint16_t w = 0; memcpy(v+22, &w, 2); assert(!classify(m.ws_head_nodes, v));
    v[20] = 6; v[21] = 12; assert(classify(m.ws_head_nodes, v)); /* secondary head */
    w = 32767; memcpy(v+22, &w, 2); assert(!classify(m.ws_head_nodes, v)); /* unused second bone */
    v[20] = 16; assert(classify(m.ws_head_nodes, v)); /* hair descendant */
    shadow_model_flags(&m, "characters\\cyborg\\cyborg"); assert(!m.ws_head_nodes);
    assert(!classify(m.ws_head_nodes, v)); /* Chief unchanged */
    m.shadow_hero = 1; shadow_model_flags(&m, "characters\\captain\\captain"); assert(m.ws_head_nodes);
    m.shadow_hero = 2; shadow_model_flags(&m, "characters\\marine_armored\\marine_armored"); assert(m.ws_head_nodes);
    m.shadow_hero = 0; shadow_model_flags(&m, "cinematics\\johnson\\johnson"); assert(m.ws_head_nodes);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / "head.c", Path(tmp) / "head.exe"
            src.write_text(source, encoding="utf-8")
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), str(src), "-o", str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


class WiringTests(unittest.TestCase):
    def test_value_and_tables(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("VIDEO_SHADOW_WORLD_SERIES 12", menu_h)
        self.assertIn("VIDEO_SHADOW_COUNT 15", menu_h)
        self.assertIn("video_shadow_mesh[VIDEO_SHADOW_COUNT] = { 0, 0, 0, 0, 0, 0, 0, 3, 0, 0, 0, 1, 2, 3, 1 }", menu_c)   # 3: CALIBUR, 2: WORLD SERIES (COLOUR)
        self.assertIn("WORLD SERIES", (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # video_row_text, menu_draw.c

    def test_collected_at_the_hero_and_sent_with_the_volumes(self):
        regions = function("draw_regions")
        self.assertIn("ws_cur", regions)   # the far mesh walk
        capture = function("ws_capture")
        for text in ("draw_regions(m, 1, 0,", "sm_light(", "dir_to_camera(ws_down, w->dir)"):   # straight down (2026-10-23), no longer the room's shadow_dir
            self.assertIn(text, capture)
        send = function("ws_send")
        for text in ("sm_prisms(", "near_z", "sv_emit(", "SM_PRISM_TRIS"):
            self.assertIn(text, send)
        volumes = function("draw_shadow_volumes")
        self.assertIn("ws_send(", volumes)
        # a character over the caps is clustered, not handed the limb prisms (her request 2026-10-23): the finest cell that fits, kept per model
        for text in ("sm_begin_cell(&w->mesh, sm_cell_size(level, unit))", "m->ws_level", "level + 1 >= SM_CELL_LEVELS", "!w->mesh.full"):
            self.assertIn(text, capture)
        self.assertIn("sm_cell_key(ws_cur->cell, n0, vs, key);", function("ws_part"))
        self.assertIn("uint8_t ws_level;", LEVEL)
        self.assertIn("sv_pick_nodes", function("shadow_hero_capture"))   # the hero list still comes from the node picks (the prisms themselves are not drawn for a mesh value any more)

    def test_calibur_is_flat_and_world_series_keeps_the_prism(self):
        """CALIBUR (her order 2026-10-23: no self cast, 'puts it flat over the ground'): ws_send flattens for CALIBUR only."""
        send = function("ws_send")
        self.assertIn("sm_prisms(&w->mesh, v, w->dir, point, normal, flat, tris + total)", send)   # Brooks: a closed volume per lit triangle (2026-10-23: the one-volume form cancelled by parity)
        volumes = function("draw_shadow_volumes")
        self.assertIn("ws_send(&ws_hero[h->mesh], point, normal, shadow_mesh_mode == MESH_CALIBUR, &list_open, &tris_left)", volumes)
        header = (ROOT / "src/shadow_mesh.h").read_text(encoding="utf-8")
        for text in ("#define SM_FLAT_TOP 0.12f", "unsigned sm_flatten(", "Calibur just takes the shadow and puts it flat over the ground"):
            self.assertIn(text, header)
        for doc, text in (("README.md", "laid FLAT on the floor"), ("docs/CONTROLS.md", "FLATTENED"), ("docs/PERF_NOTES.md", "CALIBUR flat")):
            self.assertIn(text, (ROOT / doc).read_text(encoding="utf-8"), doc)

    def test_credit_and_the_measured_reason_for_the_extrusion(self):
        header = (ROOT / "src/shadow_mesh.h").read_text(encoding="utf-8")
        for text in ("John Brooks", "Used with permission by John Brooks", "0.2 % of the floor", "world space ones below"):
            self.assertIn(text, header)
        code = (ROOT / "src/shadow_mesh.c").read_text(encoding="utf-8")
        for text in ("KMY_", "kmChange", "_StFloatDec", "Draw_SetupStoreQ", "100000240", "Ren_"):   # none of his code or constants is in the implementation
            self.assertNotIn(text, code)

    def test_the_caps_and_the_clustering_are_documented(self):
        header = (ROOT / "src/shadow_mesh.h").read_text(encoding="utf-8")
        for text in ("#define SM_MAX_LIT 100", "#define SM_MAX_EDGES 180", "SM_CELL_LEVELS 8", "the walk is CLUSTERED", "starts at the sole"):
            self.assertIn(text, header)
        for doc, text in (("README.md", "limb blocks"), ("docs/CONTROLS.md", "limb prisms"), ("docs/PERF_NOTES.md", "limb prisms")):
            self.assertIn(text, (ROOT / doc).read_text(encoding="utf-8"), doc)
        self.assertIn("250 to 560 for a body", (ROOT / "README.md").read_text(encoding="utf-8"))   # the frame's 1,536 hardware shadow triangles (250 to 560 for a body: ...)
        self.assertIn("CLUSTERED when it is over", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))

    def test_a_world_series_hero_never_receives_its_own_volumes(self):
        """The user's boot of batch 9 (Captain Keyes close-up): hard triangular holes across face, neck and chest = the far mesh's columns on the near mesh. The mesh heroes'
        opaque parts take no modifier bit; since 2026-10-23 no mesh value has limb prisms at all."""
        level = LEVEL
        self.assertIn("prim_mod_cmd = sv_hero && (!shadow_mesh_mode || (WS_SELF_CAST && shadow_mesh_mode != MESH_CALIBUR)) ? shadow_mod_cmd : 0;", level)   # no limb prisms on a mesh value (2026-10-23): nothing for a mesh-less character to receive either
        self.assertIn("prim_mod_cmd = shadow_mesh_mode && !(WS_SELF_CAST && shadow_mesh_mode != MESH_CALIBUR) ? 0 : shadow_mod_cmd;", function("gallery_shadow_capture"))
        # the mesh is captured BEFORE the receiver decision in both paths
        i = level.index("shadow_heroes[shadow_hero_count - 1].mesh = (int8_t)ws_capture(m, pl, placement_order[k].i, (uint8_t)sv_class, dist2);")
        self.assertLess(i, level.index("prim_mod_cmd = sv_hero && (!shadow_mesh_mode"))
        g = function("gallery_shadow_capture")
        self.assertLess(g.index("ws_capture(m, pl, 0,"), g.index("prim_mod_cmd = shadow_mesh_mode"))

if __name__ == "__main__":
    unittest.main()
