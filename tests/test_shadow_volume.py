"""Shadow volumes (src/shadow_volume.c, docs/archive/campaign/CAMPAIGN_PRESENTATION.md "Shadow volumes"): the portable prisms and near clip on the host, and the
level.c wiring: the opaque modifier list opened only for OBJECT SHADOWS 16 CAST / 16 VOLUME, the cheap-shadow bit on the opaque BSP, the global
factor once a frame, the modifier triangles charged to the translucent list's vertex budget."""
import unittest

from test_depth_cues import LEVEL, ROOT, build_and_run, function


class HostTests(unittest.TestCase):
    def test_shadow_volume(self):
        self.assertIn("shadow_volume_test: ok", build_and_run("shadow_volume_test.c", ["shadow_volume.c", "shadow.c"]))


class WiringTests(unittest.TestCase):
    def test_modifier_bin_only_with_volumes(self):
        start = function("level_pvr_start")
        self.assertIn("p.opb_sizes[PVR_LIST_OP_MOD] = PVR_BINSIZE_8;", start)
        self.assertIn("video_shadow_volume[", start)
        self.assertIn("OP_MOD", start)   # the measured VRAM line

    def test_frame_order_and_budget(self):
        render = LEVEL[LEVEL.index("scene_first_list(PVR_LIST_OP_POLY);"):]
        op_end = render.index("draw_list(0);")
        vol = render.index("draw_shadow_volumes()")
        tr = render.index("pvr_list_begin(PVR_LIST_TR_POLY);")
        self.assertLess(op_end, vol)
        self.assertLess(vol, tr)
        volumes = function("draw_shadow_volumes") + function("sv_emit") + function("sv_emit_screen")   # sv_emit_screen: the headers and the list (shared with ws_send)
        for text in ("pvr_list_begin(PVR_LIST_OP_MOD);", "pvr_set_shadow_scale(", "PVR_MODIFIER_INCLUDE_LAST_POLY", "sv_vertex_units("):
            self.assertIn(text, volumes)
        self.assertIn("mod_vertex_charge", function("draw_list"))

    def test_only_the_bsp_and_heroes_receive(self):
        self.assertIn("prim_mod_cmd", function("world_header"))
        lst = function("draw_list")
        self.assertIn("prim_mod_cmd = !translucent ? shadow_mod_cmd : 0;", lst)

    def test_heroes(self):
        hero = function("shadow_hero_of")
        for text in ("m->cortana", "m->chief", "pl->variant == 100", "non_speaking", "cinema_mode", "pl->seated"):
            self.assertIn(text, hero)


class SettingsTextTests(unittest.TestCase):
    def test_docs_name_the_value(self):
        readme = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertNotIn("SHADOW MAP", readme)   # SHADOW MAP LOW / HIGH removed 2026-12-02 (her order); ROCKFORT is Balanced again
        self.assertIn("Rockfort low (Balanced), Rockfort high (Fidelity)", readme)
        self.assertIn("CALIBUR's body (index 7 until 2026-10-25, was HEDGEHOG (HIGH) = 16 VOLUME", controls)
        self.assertNotIn('"SHADOW MAP LOW"', (ROOT / "src/menu_draw.c").read_text(encoding="utf-8"))   # video_row_text, menu_draw.c: the name went with the value (2026-12-02)


if __name__ == "__main__":
    unittest.main()
