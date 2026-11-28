"""SH4DOW MAP (src/shadow_map.h, level.c shmap_*, OBJECT SHADOWS value 13, F-SHADOW-MAP 2026-11-27): the portable floor-shadow mask on the host and its wiring."""
import re
import unittest

from test_depth_cues import ROOT, build_and_run, function


class HostTests(unittest.TestCase):
    def test_shadow_map(self):
        self.assertIn("shadow_map_test: ok", build_and_run("shadow_map_test.c", ["shadow_map.c"]))


class WiringTests(unittest.TestCase):
    def setUp(self):
        self.level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def test_the_value_and_the_tables(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("#define VIDEO_SHADOW_MAP 13", menu_h)
        self.assertIn("#define VIDEO_SHADOW_DEFAULT VIDEO_SHADOW_MAP", menu_h)   # Balanced and RESTORE DEFAULTS (Lead 2026-11-27)
        self.assertIn("#define VIDEO_SHADOW_MENU 7", menu_h)                    # YOKOSUKA retired
        for name in ("volume", "mesh", "vehicles", "heroes", "seated", "play_cap"):   # value 13 and the retired 15: no volume, no mesh, no vehicle volumes, no cap, no rider
            row = [int(x) for x in re.search(r"video_shadow_" + name + r"\[VIDEO_SHADOW_COUNT\] = \{([0-9, ]+)\}", menu_c).group(1).split(",")]
            self.assertEqual((row[13], row[15]), (0, 0), name)
        kept = [x.strip() for x in re.search(r"video_shadow_kept\[VIDEO_SHADOW_COUNT\] = \{([^}]+)\}", menu_c).group(1).split(",")]
        self.assertEqual(kept[15], "VIDEO_SHADOW_MAP")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('"SH4DOW MAP"', draw)
        self.assertIn('"Software self shadow mapping on nearby characters."', draw)
        for word in ("CALIBUR", "YOKOSUKA"):   # no player text names them any more (code history and the tracker keep the names)
            self.assertNotIn(f'"{word}"', draw)

    def test_the_masks_always_draw_bilinear_through_their_own_headers(self):
        """Lead 2026-11-27: the soft edge IS the bilinear stretch, whatever TEXTURE FILTER says: the headers are compiled once here, never patched by prim_world's mode2."""
        frame = function("shmap_alloc", self.level)   # compiled once at the load (Parity 2026-11-27), not at the first frame
        self.assertIn("PVR_FILTER_BILINEAR", frame)
        self.assertIn("pvr_poly_compile(&shmap_hdr[b][k], &c);", frame)
        self.assertIn("PVR_BLEND_ZERO", frame)
        self.assertIn("PVR_BLEND_INVDESTCOLOR", frame)
        self.assertNotIn("prim_world", function("shmap_draw", self.level))
        self.assertIn("pvr_prim(&shmap_hdr[x->buf][k], sizeof(shmap_hdr[0][0]));", function("shmap_draw", self.level))

    def test_flow(self):
        level = self.level
        self.assertIn("static ws_walk_t ws_tmp __attribute__((aligned(32)));", level)   # the mask's work area: 32 aligned upload source
        self.assertIn("#define WS_HEROES 4", level)
        self.assertIn("#define FAIRY_CAPTURES (FAIRY_CASTERS + 4)", level)
        self.assertIn("shadow_map_on = video_shadow_kept[s] == VIDEO_SHADOW_MAP;", level)
        self.assertIn("shmap_capture(m, placement_order[k].i, dist2);", level)   # the opaque pass, a rider (seated / aboard) never
        self.assertIn("!pl->seated &&\n            !(pl->actor >= 0 && pl->actor < GP_MAX_ACTORS && actor_vehicle[pl->actor]))\n            shmap_capture", level)
        draws = function("draw_shadows", level)
        self.assertIn("shmap_frame();", draws)
        self.assertIn("intensity *= 1.0f - map_w;", draws)   # the cones take what the mask does not
        self.assertIn("shmap_make(map_slot, q->placement, P->hit, P->normal, L->shadow_dir, colour, map_base,", draws)
        self.assertIn("shmap_draw();", draws)
        capture = function("shmap_capture", level)
        self.assertIn("dist2 >= lim * lim", capture)
        self.assertIn("view_to_world(view, pts[i]);", capture)
        self.assertIn("shmap_vram == 2", capture)   # no VRAM: the cones keep every character
        make = function("shmap_make", level)
        self.assertIn("pvr_txr_load(w->tex, shmap_tex[x->buf][slot], sizeof(w->tex));", make)
        self.assertIn("SHMAP_ALPHA_SCALE", make)
        self.assertIn("SHADOW_LIFT", make)

    def test_the_masks_are_taken_at_the_load_and_named_in_the_ledger(self):
        """Parity 2026-11-27: Balanced defaults to SH4DOW MAP, so its 6 KB of masks are taken before the fit pass (the reserve sees them) and named in the VRAM LEDGER, not at the first frame."""
        level = self.level
        load = function("shmap_load_vram", level)
        self.assertIn("video_shadow_kept[shadow_setting] != VIDEO_SHADOW_MAP", load)
        self.assertIn('VRAM LEDGER: SH4DOW MAP masks %s %lu KB, %lu -> %lu KB free', load)
        self.assertEqual(level.count("shmap_load_vram();"), 2)   # the campaign load and the multiplayer load, each before fit_room
        for call in re.finditer(r"shmap_load_vram\(\);[^\n]*\n([^\n]*)", level):
            self.assertIn("fit_room(lazy_reserve)", call.group(1))
        self.assertIn("shmap_alloc();", function("shmap_frame", level))   # a cutscene load keeps them lazy
        header = (ROOT / "src/shadow_map.h").read_text(encoding="utf-8")
        self.assertNotIn("__builtin_sqrtf", header)   # SH4ZAM first (Parity 2026-11-27)
        self.assertIn("shz_inv_sqrtf(len2)", header)

    def test_costs_and_docs(self):
        header = (ROOT / "src/shadow_map.h").read_text(encoding="utf-8")
        for text in ("#define SHMAP_SIDE 16", "#define SHMAP_QUAD_WU 1.12f", "#define SHMAP_RANGE_FULL 8.0f", "#define SHMAP_RANGE_END 10.0f", "#define SHMAP_TARGET 4", "#define SHMAP_HOLD 1.15f", "#define SHMAP_RAMP 0.25f"):
            self.assertIn(text, header)
        guide = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("**SH4DOW MAP**", guide)
        self.assertIn("SH4DOW MAP", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))
        self.assertIn("F-SHADOW-MAP", (ROOT / "docs/plans/FEATURE_GAPS.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
