"""DREAMCAST MAGIC, the extras model viewer (src/gallery.h, level.c level_gallery, docs/plans/DREAMCAST_MAGIC.md). A DEPARTURE the user asked for
(2026-10-22): its own mode from the main menu; gameplay frames, saves and settings never see it."""
import re
import struct
import unittest
from pathlib import Path

from test_depth_cues import LEVEL, ROOT, build_and_run, function

MAPS = ["a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"]   # map.h order: bit = index


def catalog():
    src = (ROOT / "src/gallery.h").read_text(encoding="utf-8")
    rows = re.findall(r'\{ GALLERY_TAB_(\w+), (\d), "([^"]+)", "([^"]+)", (NULL|"[^"]+"), 0x([0-9a-f]+)u, 0x([0-9a-f]+)u \}', src)
    return [(t, int(s), label, tag.replace("\\\\", "\\"), None if alt == "NULL" else alt.strip('"').replace("\\\\", "\\"), int(m, 16), int(a, 16))
            for t, s, label, tag, alt, m, a in rows]


def model_names(m):
    """The tag names models.pak of assets_build/<m> holds, or None when the map is not built."""
    base = ROOT / "assets_build" / m
    if not (base / "models.pak").is_file() or not (base / "tagindex.bin").is_file():
        return None
    ti = (base / "tagindex.bin").read_bytes()
    md = (base / "models.pak").read_bytes()
    names = set()
    for k in range(struct.unpack_from("<I", md, 4)[0]):
        tag = struct.unpack_from("<I", md, 8 + k * 12)[0]
        off = struct.unpack_from("<I", ti, 8 + tag * 12 + 4)[0]
        names.add(ti[off:ti.index(b"\0", off)].decode())
    return names


class HostTests(unittest.TestCase):
    def test_policy(self):
        self.assertIn("gallery_test: ok", build_and_run("gallery_test.c", []))


class CatalogTests(unittest.TestCase):
    def test_masks_match_the_built_paks(self):
        rows = catalog()
        self.assertGreater(len(rows), 50)
        built = {m: model_names(m) for m in MAPS}
        if not any(built.values()):
            self.skipTest("no built map paks")
        for tab, sub, label, tag, alt, mask, alt_mask in rows:
            for name, bits in ((tag, mask), (alt, alt_mask)):
                if not name:
                    continue
                for i, m in enumerate(MAPS):
                    if built[m] is None:
                        continue
                    self.assertEqual(bool(bits >> i & 1), name in built[m], f"{label}: {name} in {m}")

    def test_tabs_and_rulings(self):
        rows = catalog()
        self.assertEqual({r[0] for r in rows}, {"HEROES", "HUMANS", "ENEMY", "VEHICLES", "WEAPONS", "PROPS"})
        self.assertEqual({r[1] for r in rows if r[0] == "ENEMY"}, {0, 1, 2})   # COVENANT / FLOOD / FORERUNNER (user 2026-10-22)
        self.assertIn("scenery\\halo\\halo", [r[3] for r in rows if r[0] == "HEROES"])   # the ring is a hero
        cortana = [r for r in rows if "cortana\\" in r[3] and r[0] == "HEROES"]
        self.assertEqual(len(cortana), 1)   # Halo 2 Cortana only: her two tags carry the one package (apply_preferred_models.py)
        self.assertNotIn("H2_Cortana", " ".join(r[3] for r in rows))
        self.assertFalse([r for r in rows if "\\fp\\" in r[3]])   # first person models have no arms


class WiringTests(unittest.TestCase):
    def test_gameplay_paths_unchanged_when_off(self):
        prim = function("prim_world")
        self.assertIn("if (fog || prim_mod_cmd || gallery_bias)", prim)
        self.assertIn("if (gallery_bias) f.mode2 = (f.mode2 & ~(0xFu << 8)) | ((uint32_t)(gallery_bias & 0xFu) << 8);", prim)
        self.assertIn("gallery_on ? GALLERY_SIDE_LIMIT : texcap_limit(tex_cap_on, scope)", function("texture_for_scope"))
        for name in ("draw_models", "draw_regions", "render_world", "level_view", "level_campaign", "load_assets", "load_models"):
            self.assertNotIn("gallery", function(name), name)
        writes = re.findall(r"\bgallery_(on|bias)\s*=\s*([^;=]+);", LEVEL)
        self.assertTrue(writes)
        gallery = function("level_gallery")
        for flag, value in writes:   # every write sits in the gallery's own code
            self.assertTrue(value.strip() in ("0", "1") or "gallery_mip_bias" in value, (flag, value))
        self.assertIn("gallery_on = 0;", gallery[gallery.rindex("for (;;)"):])
        self.assertIn("gallery_bias = 0;", gallery[gallery.rindex("for (;;)"):])
        frame = function("gallery_frame")
        self.assertEqual(frame.count("gallery_bias = 0;"), 2)   # off again after each model pass, before the overlay

    def test_leaves_the_menu_as_found(self):
        gallery = function("level_gallery")
        tail = gallery[gallery.rindex("for (;;)"):]
        for text in ("gallery_close_map();", "hud_shutdown();", "menu_pvr_start();", "GALLERY leave"):
            self.assertIn(text, tail)
        self.assertIn("GALLERY enter", gallery)
        self.assertIn("unload_assets();", function("gallery_close_map"))
        self.assertIn("render_drain();", function("gallery_close_map"))
        for text in ("settings_save", "save_write", "save_vmu", "->dirty", "vmu_"):
            self.assertNotIn(text, gallery)
            self.assertNotIn(text, function("gallery_load_entry"))
        self.assertIn("video_t vg = video ? *video : (video_t){ 0 };", gallery)   # a copy: the menu's options are untouched

    def test_same_render_path(self):
        p = function("gallery_model_pass")
        for text in ("build_ctx(m, pl, NULL, NULL);", "draw_regions(m, 0, translucent, pl->variant);", "env_light_update(m, pl, NULL);", "model_detail_queue["):
            self.assertIn(text, p)
        self.assertIn("load_slot(model_pak, model_index, slot,", function("gallery_load_entry"))
        self.assertIn("tier_pak_open();", function("gallery_load_entry"))
        self.assertIn("draw_detail();", function("gallery_frame"))
        self.assertIn("space_backdrop_load();", function("gallery_backdrops_load"))
        self.assertIn("if (sky_available && map_current() == MAP_A10) space_backdrop_load();", function("load_assets"))

    def test_controls_follow_the_scheme(self):
        g = function("level_gallery")
        for act in ("ACT_LOOK_RIGHT", "ACT_LOOK_UP", "ACT_STRAFE_RIGHT", "ACT_FORWARD", "ACT_FIRE", "ACT_ZOOM", "ACT_SWITCH_WEAPON"):
            self.assertIn(act, g)
        self.assertIn("ctl->invert_y", g)
        self.assertIn("controls_eval(map,", g)

    def test_menu_row(self):
        menu_h = (ROOT / "src/menu.h").read_text(encoding="utf-8")
        self.assertIn("#define GALLERY_MODE 1", menu_h)
        self.assertIn("#define MAIN_ROWS (5 + GALLERY_MODE)", menu_h)
        menu_c = (ROOT / "src/menu.c").read_text(encoding="utf-8")
        self.assertIn("if (m->campaign_active) return MENU_SILENT;", menu_c)
        main_c = (ROOT / "src/main.c").read_text(encoding="utf-8")
        self.assertIn('"DREAMCAST MAGIC"', main_c)
        self.assertIn("level_gallery(&menu.controls,&menu.video);", main_c)


class DocsTests(unittest.TestCase):
    def test_docs_say_it(self):
        readme = (ROOT / "README.md").read_text(encoding="utf-8")
        self.assertIn("DREAMCAST MAGIC", readme)
        controls = (ROOT / "docs/CONTROLS.md").read_text(encoding="utf-8")
        self.assertIn("DREAMCAST MAGIC", controls)


if __name__ == "__main__":
    unittest.main()
