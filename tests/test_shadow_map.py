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
        self.assertIn("#define VIDEO_SHADOW_MENU 8", menu_h)                    # YOKOSUKA retired
        for name in ("volume", "mesh", "vehicles", "heroes", "seated"):   # value 13 and the retired 15: no volume, no mesh, no vehicle volumes, no cap, no rider
            row = [int(x) for x in re.search(r"video_shadow_" + name + r"\[VIDEO_SHADOW_COUNT\] = \{([0-9, ]+)\}", menu_c).group(1).split(",")]
            self.assertEqual((row[13], row[15]), (0, 0), name)
        kept = [x.strip() for x in re.search(r"video_shadow_kept\[VIDEO_SHADOW_COUNT\] = \{([^}]+)\}", menu_c).group(1).split(",")]
        self.assertEqual(kept[15], "VIDEO_SHADOW_MAP")
        draw = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('"SHADOW MAP LOW"', draw)
        self.assertIn('"Soft shadows under the nearest characters and vehicles."', draw)
        for word in ("CALIBUR", "YOKOSUKA"):   # no player text names them any more (code history and the tracker keep the names)
            self.assertNotIn(f'"{word}"', draw)

    def test_the_masks_always_draw_bilinear_through_their_own_headers(self):
        """Lead 2026-11-27: the soft edge IS the bilinear stretch, whatever TEXTURE FILTER says: the header is compiled here for each quad (one 32 B header, not 24 kept ones: -736 B of bss, Lead's trim 2026-11-27), never patched by prim_world's mode2."""
        draw = function("shmap_draw", self.level)
        self.assertIn("PVR_FILTER_BILINEAR", draw)
        self.assertIn("pvr_poly_compile(&shmap_hdr, &c);", draw)
        self.assertIn("PVR_BLEND_ZERO", draw)
        self.assertIn("PVR_BLEND_INVDESTCOLOR", draw)
        self.assertNotIn("prim_world", draw)
        self.assertIn("pvr_prim(&shmap_hdr, sizeof(shmap_hdr));", draw)
        self.assertNotIn("pvr_poly_compile", function("shmap_pool_vram", self.level))   # the load only takes the textures

    def test_flow(self):
        level = self.level
        self.assertIn("static ws_walk_t ws_tmp __attribute__((aligned(32)));", level)   # the mask's work area: 32 aligned upload source
        self.assertIn("#define WS_HEROES 4", level)
        self.assertIn("#define FAIRY_CAPTURES (FAIRY_CASTERS + 4)", level)
        self.assertIn("shadow_map_on = video_shadow_kept[s] == VIDEO_SHADOW_MAP || video_shadow_kept[s] == VIDEO_SHADOW_HIGH;", level)
        self.assertIn("shmap_capture(m, placement_order[k].i, dist2);", level)   # the opaque pass, a rider (seated / aboard) never
        self.assertIn("!pl->seated &&\n            !(pl->actor >= 0 && pl->actor < GP_MAX_ACTORS && actor_vehicle[pl->actor]))\n            shmap_capture", level)
        draws = function("draw_shadows", level)
        self.assertIn("shmap_frame();", draws)
        self.assertIn("intensity *= 1.0f - map_w;", draws)   # the cones take what the mask does not
        self.assertIn("const float map_w = shmap_char_weight(map_slot);", draws)   # #486 A2: a time swap (slot ramp x hand-off band), no distance fade
        level_text = level
        self.assertIn("shmap_hand_update(sl, shz_sqrtf(d2[j]), zoom0, cut, dt);", level_text)
        self.assertIn("if (cut) { sl->ramp = sl->target ? 1.0f : 0.0f;", level_text)   # Gouache: a camera cut snaps, no fade carried across the shot
        self.assertIn("shmap_make(map_slot, q->placement, P->hit, P->normal, L->shadow_dir, colour, map_base,", draws)
        self.assertIn("shmap_draw();", draws)
        capture = function("shmap_capture", level)
        self.assertIn("dist2 >= lim * lim", capture)
        self.assertIn("view_to_world(view, pts[i]);", capture)
        self.assertIn("shmap_vram[0] == 2", capture)   # no VRAM: the cones keep every character
        make = function("shmap_make", level)
        self.assertIn("shmap_upload(0, (unsigned)slot, &w->bits);", make)
        self.assertIn("pvr_txr_load(w->tex, (char *)shmap_tex[x->buf][slot]", function("shmap_upload", level))   # chunks of 1 KB: the 32 aligned work area, never the whole 8 KB
        self.assertIn("SHMAP_ALPHA_SCALE", function("shmap_upload", level))
        self.assertIn("SHADOW_LIFT", make)

    def test_the_masks_are_taken_at_the_load_and_named_in_the_ledger(self):
        """Parity 2026-11-27: Balanced defaults to SH4DOW MAP, so its 6 KB of masks are taken before the fit pass (the reserve sees them) and named in the VRAM LEDGER, not at the first frame."""
        level = self.level
        load = function("shmap_load_vram", level)
        self.assertIn("video_shadow_kept[shadow_setting] != VIDEO_SHADOW_MAP", load)
        self.assertIn('VRAM LEDGER: SHADOW MAP masks %s, characters %u KB, vehicles %u KB, flyers %u KB, %lu -> %lu KB free', load)
        self.assertEqual(level.count("shmap_load_vram();"), 2)   # the campaign load and the multiplayer load, each before fit_room
        for call in re.finditer(r"shmap_load_vram\(\);[^\n]*\n([^\n]*)", level):
            self.assertIn("fit_room(lazy_reserve)", call.group(1))
        self.assertIn("shmap_pool_vram(p);", function("shmap_frame", level))   # a cutscene load keeps them lazy
        header = (ROOT / "src/shadow_map.h").read_text(encoding="utf-8")
        self.assertNotIn("__builtin_sqrtf", header)   # SH4ZAM first (Parity 2026-11-27)
        self.assertIn("shz_inv_sqrtf(len2)", header)

    def test_vehicles_and_flyers(self):
        """Lead + Gouache 2026-11-27: every vehicle's far mesh straight down into a mask (32 x 32 in range, 64 x 64 for a flyer beyond), the box only where a mask is not."""
        level = self.level
        header = (ROOT / "src/shadow_map.h").read_text(encoding="utf-8")
        for text in ("#define SHMAP_VEH_SIDE 32", "#define SHMAP_VEH_SUB 2", "#define SHMAP_FLY_SIDE 64", "#define SHMAP_FLY_SUB 1", "#define SHMAP_VEH_RANGE_FULL 9.2f", "#define SHMAP_VEH_RANGE_END 12.2f",
                     "#define SHMAP_VEH_TARGET 3", "#define SHMAP_VEH_SLOTS 4", "#define SHMAP_FLY_TARGET 2", "#define SHMAP_FLY_SLOTS 2"):
            self.assertIn(text, header)
        cap = function("shmap_veh_capture", level)
        self.assertIn("if (far && !m->shadow_flyer) return;", cap)   # a ground vehicle beyond 37 m: nothing
        self.assertIn("draw_regions(m, 1, 0, pl_variant_key(pl));", cap)   # the far mesh, the walk the WORLD SERIES hero shares
        self.assertIn("pl->corpse || pl->seated", cap)
        self.assertIn("shmap_work.vbits[vi]", cap)
        self.assertIn("(shmap_vcur) shmap_veh_part(m, part); else ws_part(m, part);", level)
        make = function("shmap_veh_make", level)
        self.assertIn("SHMAP_VEH_DROP", make)   # the floor looked for 400 wu down: a flyer is high
        self.assertIn("shadow_intensity(1e30f,", make)   # no size fade: a distant flyer keeps its shadow
        self.assertNotIn("fraction * ", make)   # no height fade
        draw = function("shmap_draw", level)
        self.assertIn("p == 1 && !x->fly ? shmap_band_wu(x->dist, zoom, SHMAP_VEH_RANGE_FULL, SHMAP_VEH_RANGE_END) : 1.0f", draw)   # ground vehicles fade 28 -> 37 m, flyers never
        shadows = function("draw_shadows", level)
        self.assertIn("box_keep = 1.0f - shmap_sl[vs].ramp;", shadows)
        self.assertIn("intensity * fade * box_keep", shadows)
        self.assertIn("if (!count) { shmap_draw(); return; }", shadows)
        for tag in ("banshee", "c_dropship", "pelican", "phantom", "fighterbomber"):
            self.assertIn(tag, level[level.index("m->shadow_flyer = !strncmp"):level.index("m->shadow_flyer = !strncmp") + 600])
        load = function("shmap_load_vram", level)
        self.assertIn("need[1] |= models[i].shadow_vehicle; need[2] |= models[i].shadow_flyer;", load)

    def test_costs_and_docs(self):
        header = (ROOT / "src/shadow_map.h").read_text(encoding="utf-8")
        for text in ("#define SHMAP_SIDE 16", "#define SHMAP_QUAD_WU 1.12f", "#define SHMAP_HAND_TO 10.5f", "#define SHMAP_HAND_BACK 9.5f", "#define SHMAP_TARGET 4", "#define SHMAP_HOLD 1.15f", "#define SHMAP_RAMP 0.25f"):
            self.assertIn(text, header)
        guide = (ROOT / "docs/GAME_GUIDE.md").read_text(encoding="utf-8")
        self.assertIn("**SHADOW MAP**", guide)
        self.assertIn("SHADOW MAP", (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8"))
        self.assertIn("F-SHADOW-MAP", (ROOT / "docs/plans/FEATURE_GAPS.md").read_text(encoding="utf-8"))


if __name__ == "__main__":
    unittest.main()
